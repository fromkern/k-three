<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Kernel handoff for the full Trinitas service manager

See [the Linux console profile](linux-console.md) for the implemented
startup, executable and descriptor contract. The original audit below
records the baseline before that integration.

## December 13 baseline

Audit: current Documentation/k3/03-syscall-abi.md explicitly labels Linux trap
paths preliminary; 08 specifies the compiler C-call ABI; 13 specifies T27 word
storage; 33 reports no complete kernel image reaching start_kernel(), and an
incomplete Linux user exception dispatcher. LINUX_PROGRESS.md reports no native
userspace execution. No Linux process interface is newly verified by these docs.
Trinitas consequently adds no guessed trap, syscall number or UAPI structure.

Implemented now: tr_entry_call receives argc, argv, envp and options using the
existing normal C ABI (r0,r1,r2,r4; full-width pointers). An assembly VM fixture
calls it at low and high image placements, validates vectors, dispatches a real
utility/runtime callback and checks status/finalization. This is an internal
C-call boundary. It does not select a Linux initial stack or loader register ABI.
The loader adapter must translate a future agreed OS entry into this call.

| Kernel contract to freeze and prove | Consumer ready in Trinitas |
| --- | --- |
| Native executable container, load permissions/segments, entry privilege, initial stack extent, relocation and full-address handling | Native separately compiled runtime/entry/utility K3O and assembly entry fixture |
| argc/vector placement, mapped readable slots and strings, NUL sentinel rules, char-cell counts, env ownership and lifetime; optional auxv definition | Bounded tr_runtime_init and tr_entry_call, per-string and total-cell budgets |
| Trap dispatch mechanism, syscall selector and argument/result registers, preserved registers, native errno domain and interrupted-operation semantics | Explicitly unavailable native I/O; userspace operation tables ready for an adapter |
| Nonreturning exit/_exit, exit status domain, descriptor flush/close ownership | Reverse finalizers/flush and termination-return failure handling |
| Real read/write/open/close/dup, short I/O, CLOEXEC, fd allocation/close semantics and console access | Native utility frontend, stream bridge and shell descriptor lifecycle |
| pipe endpoints, fork/clone memory sharing and signal inheritance, exec replacement or error, executable-loading handshake | Native-capable shell pipeline executor and real host reference tests |
| wait-any/nohang/atomic wait, native decoded exit/signal status, init orphan adoption and kill semantics | Boot wait receipts, existing service lifecycle, shell PID ownership/cancel/reap |
| getpid and true init identity, console node or inherited descriptors, root cwd/env, mkdir and mounted-fs identity queries, proc/sysfs/devtmpfs/tmpfs mount contract | PID1 boot coordinator with explicit verify after existing/busy results |
| Monotonic clock layout and units, signal mask/actions, pending delivery and atomic event wait | Existing elapsed-time restart/timeout policies; native event-loop adapter pending |
| uid/gid/groups, trusted local IPC endpoint/peer credentials and exact frame truncation behavior | Version1 request codec and trusted-peer authorization policy; transport unavailable |
| Service stop completion, filesystem sync, reboot/poweroff authorization and nonreturn/failure semantics | Reverse service shutdown and boot coordinator; returning shutdown remains failure |
| [uname and sysinfo records](../../Documentation/k3/03-syscall-abi.md) | Native kfetch verified over the UART without procfs |
| Secure credential store, console/session ownership, authentication and credential transition primitives | Locked root template; account parser; all login attempts denied |

Kernel verification must exercise real operations under Linux, including exec
failure versus success, stdin/out/err, inherited descriptors, short/interrupted
I/O, orphan reaping and full-address arguments. A declared syscall number or
constant-success host simulation path is insufficient. No current rootfs is
bootable. Native VM fixtures and host process tests must remain separately
labelled from the eventual Linux userspace execution evidence.

Next integration sequence: publish/freeze entry and trap/UAPI contracts in the
kernel session, verify minimal getpid/write/exit execution, implement the Trinitas
native adapter, run echo/true/false and stdin filters, then fork/exec/pipes/wait,
PID1 mounts/services, authenticated IPC and shutdown. Only then install checked
native Linux images and /init into a bootable rootfs. Secure login follows its
additional credential/authentication requirements.
