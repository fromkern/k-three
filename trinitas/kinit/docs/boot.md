<!-- SPDX-License-Identifier: EUPL-1.2 -->
# PID 1 boot coordinator

`include/boot.h` and `src/boot.c` implement the portable boot/supervision/shutdown
control flow. They perform no system calls, output, MMIO or process operations.
The caller must perform each requested operation and acknowledge its actual
result. An action remains pending until then.

`ki_boot_init_console` selects the [Linux ramfs profile](../../docs/linux-console.md).
It requires GETPID, ENVIRONMENT and CONSOLE_SHELL. Linux supplies the root
cwd and inherited standard descriptors. A successful prompt write moves
the coordinator to RUNNING with no managed children or mounted services.
An environment or startup error uses the same DEGRADED and retry states
as the service manager.

## Full service profile

`ki_boot_init` requests GETPID. Only an actual result1 enables further actions;
any other nonnegative PID refuses initialization. Negative operation errors put
the coordinator in DEGRADED with the exact failed action and error. No action
is pending in DEGRADED until an explicit `ki_boot_retry` resumes the failed
operation. Managed-service exits cannot terminate the coordinator.

The startup sequence is:

1. Open /dev/console with real descriptor access suitable for standard I/O.
2. Duplicate that descriptor to0,1,2, one acknowledged action per target. The
   source is `console_fd`, target is `argument`. Close the original only if it
   exceeds2; it must not close a standard descriptor that remains in use.
3. Change cwd to /, then initialize a real process environment. The adapter must
   supply validated native environment entries (at least PATH=/sbin:/bin,
   HOME=/ and TERM=linux) through the runtime, rather than printing a message.
4. For /proc, /sys, /dev and /run, request MKDIR then MOUNT with types proc,
   sysfs, devtmpfs and tmpfs respectively. `ki_boot_path` and
   `ki_boot_filesystem` expose the current path/type. Fresh success is0.
5. Request service startup and only acknowledge SERVICES_START after the
   required boot-target transaction reaches the caller's readiness contract.
6. Enter WAIT_CHILD supervision. The adapter must wait/reap any child, not only
   a known service PID, so PID1 also reaps adopted orphans. A result above1 is
   a real reaped PID and `detail` carries separately decoded native child status.
   Known children must also be routed to the existing service engine/lifecycle;
   unknown children are already reaped, not reaped a second time. Zero reports
   no child/event; use atomic blocking wait/poll before retrying rather than
   spinning. The last real reap PID/status remain available in the state.

The internal adapter value KI_BOOT_EXISTING(1) is a normalized resource outcome,
**not a kernel errno**. MKDIR with that result requests VERIFY_DIRECTORY;
MOUNT requests VERIFY_MOUNT and does not advance. The adapter must verify the
existing path is a directory or that the exact requested filesystem type is
actually mounted there. A blind EEXIST/EBUSY-to-success translation is forbidden.
Mount source, option representations, native mount flags and error conventions
must be frozen with the kernel team before a Linux adapter is written.

No device node is fabricated by the coordinator. Early /dev/console access
requires a valid node in the initial root or a kernel-provided console/device
facility. Missing console access enters DEGRADED and can be retried after real
recovery. It never produces a fabricated successful console message. Ambiguous
close failures require adapter-side descriptor-state resolution before retry;
retrying must not close an unrelated reused descriptor.

`ki_boot_request_shutdown` accepts REBOOT or POWEROFF only after PID1 validation,
from RUNNING or recoverable DEGRADED. It requests SERVICES_STOP if services were
started. The caller must drive the existing engine's reverse dependency shutdown,
signal acknowledgments and real reaping to completion before acknowledging stop.
It then requests SYNC and the chosen platform shutdown operation. A returning
reboot/poweroff is always DEGRADED: negative errors are retained; any nonnegative
return is KI_BOOT_RETURNED. There is no successful terminal/exited state and no
assumption that sync or a delivered signal proves processes or the machine died.
Shutdown errors can be retried; startup/restart is not silently resumed during
shutdown. Pending startup actions cannot be superseded by a shutdown request
while an operation could still be in flight.

Required native interfaces for this profile include getpid, console open/dup/close, environment
entry/startup, chdir, mkdir/stat, mount/mounted-type verification, process creation
and real exec/readiness, wait-any/orphan adoption, signals/atomic event waits,
sync and authorized reboot/poweroff. All need actual kernel behavior and native
UAPI records, not just numeric declarations. This coordinator does not install
a platform adapter or /sbin/kinit. Host tests use explicit event fixtures;
`tests/native_boot.c` validates the actual machine in standalone T27 VM code,
not Linux userspace execution.

Shutdown after a failed SERVICES_START transaction conservatively requests
SERVICES_STOP: partially started children can exist even though readiness was
never acknowledged. Sync must wait for the actual cleanup acknowledgment.
