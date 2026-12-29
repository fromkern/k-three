<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Trinitas checkpoints

See [the current Linux console profile](docs/linux-console.md) for the
native /init build, kernel handoff and end-to-end validation procedure.

## 2026-12-29, T27FS v2

The services kernel upgrades v1 volumes on first mount. The 243 slots
and 397,696 data cells are shared by files, directories and PID 1 state.
The T27X loader accepts executable files on `/data`. The Linux guest
copied `/bin/kbox` to `/data/kbox`, saved an override with
`ExecStart=/data/kbox kstatd` and enabled the unit. A new VM started
kstatd as PID 14 and published that PID in `/run/kstat`. The same
disk program also ran as a child of the shell. The `--disk-upgrade`
test covers a fragmented v1 chain with a later parent slot.

## 2026-12-29, T27FS v1

The [services launcher](docs/linux-services.md#persistent-storage) starts
in `/data` on T27FS. PID 1 saves policy by unit path and restores validated
overrides, links, masks and enablement before activating the selected
target. The disk test restarted the VM and found kstatd running, its
StartLimitBurst still 123456, a masked unit and its edited definition.
After Ctrl-] a third VM entered rescue.target with the daemon disabled
and confirmed the saved rename, truncation, deletion and unit revert.
The disk-full test filled both the data area and the 27-slot catalog.
A failed enable left the unit disabled. Freeing a slot allowed retry.
Use `--disk` and `--disk-full` with `tests/test_trinitas_services.py`.
The RAM-only launcher and basic service tests still work.

## 2026-12-28

The [Linux services profile](docs/linux-services.md) boots native kinit
with a separate ksh. Guest runs exercised the private pipe interface,
process-group control, restart, journal queries and transient execution.
The K3VM tests also cover Linux halt, console restart, service readiness,
failed configuration rollback and ExecReload without a change of main PID.
PID 1 also supports marked jobs, service logging and watchdogs, timer
and path activation, manager reexecution and a userspace-only reboot.
The guide lists 65 operations supported in whole or in part by `kctl`
and 11 unsupported operations. This build used RAM only. Login, cgroups,
D-Bus and persistent logging remain outside this profile.

## 2026-12-27

The writable ramfs console now supports mkdir, touch, rm, cp, mv and
long listings via statx. The VM test verifies content and time changes,
same-inode protection, shorter overwrites, directory error handling and
a multi-page /init copy. Guest writes last until VM restart.

The Linux console runs ls, cd, pwd, uname, uptime, free and
[kfetch](kfetch/README.md). The PTY boot test checks relative file opens
after chdir, VFS directory traversal, failed path operations, the Linux
banner, CPU count, memory units and repeated system queries via TRAP #0.
The K3 hardware query supplies the guest CPU model and timer settings
without procfs. The host reference remains separate.

## 2026-12-13

Identity: Trinitas — The native userspace for K-THREE. Architecture: native T27,
27-trit balanced ternary, t27-word-v1, all3^27 pointer representations.
Work is local on main; no push, kernel/compiler/assembler/linker/shared build edits,
or changes to the existing user/licensing work. Existing kinit was already moved
by the user; commit3332521 records it as renames, retaining its tests and history.

## Implemented and integrated

- Unified Make targets host/test/debug/native/check/rootfs/initramfs and explicit
  host versus native build directories. No target automatically rebuilds the
  concurrently developed parent kernel/toolchain. Scratch uses build/tmp.
- kinit preserved: 69-case parser plus graph checks, seven lifecycle scenario
  groups, service transaction engine, logging/IPC codec, targets and host process
  adapter. New boot coordinator requires PID1, acknowledges console/std fds,
  root cwd/environment, filesystem creation/mount/verification, wait-any receipts
  and shutdown. A partially failed service start still requires service cleanup;
  a returning reboot/poweroff enters recoverable failure, never fake success. Relocated native tool paths fixed. kctl shares
  the existing source
  and codec; host requests return3 while transport is unavailable.
- klibc: native-cell memory/string primitives, checked signed T27 decimal codec,
  64-block first-fit reusable arena with split/coalescing, calloc/realloc,
  allocation/overflow failure handling, short-I/O callback wrappers, supplied
  startup/environment validation. Native transport returns abstract ENOSYS;
  no guessed kernel trap numbers or Linux startup stack are invented.
  Added bounded runtime initialization, reverse finalizers/flush and explicit
  termination-return failure. tr_entry_call accepts real argc/argv/envp through
  the documented compiler C ABI; an assembly fixture verifies the relocated
  vectors at both address placements. Raw Linux loader entry remains unknown.
- ksh: bounded native parser and environment; quote/escape/variable/status
  expansion, pipes, list/script foundations and redirection plans. Real host
  fork/execve/pipe/open/dup/wait execution, PATH lookup, scripts, cd/pwd,
  assignment/export/unset/exit and status builtins. Four-command plans,
  eight environment entries, twelve arguments per command. Added native-capable
  pipeline execution with explicit descriptor/PID ownership, concurrent launch,
  cancel/reap recovery and unresolved-child records. A real host adapter verifies
  it independently; the existing working host shell remains unchanged. Unsupported POSIX
  syntax, resource limits and snapshot semantics documented in ksh/docs/README.md.
- kutils: all19 requested commands in a host multicall implementation, command
  links generated in build/host/bin. Native callback-driven cat/head/tail,
  literal-grep and wc algorithms; checked T27 counts, bounded line/tail storage,
  real I/O errors. Native application dispatch now covers true/false/echo/clear/env
  and stdin/file cat/head/tail/literal-grep/wc through supplied I/O callbacks.
  ku_program connects real runtime argc/argv/envp and statuses to that frontend;
  absent adapters return unavailable rather than pretending an operation ran.
  Options/compatibility limits are documented in kutils/docs.md.
- kfetch: host reference reads real uname/procfs/sysconf data, explicitly labels
  host/octet units and errors on unavailable queries. No fake native system data.
- klogin: bounded native passwd-format parser, T27 IDs and name/path validation.
  Host syntax-check frontend; all actual login requests denied. No authentication
  shortcut, automatic root shell or insecure default credentials.
- Reproducible static rootfs and external newc initramfs with Trinitas identity,
  locked root account, profile, all ten targets and console configuration.
  Permissions/epoch/order fixed and manifest hashes retained. No host program
  or VM harness installed. Manifest bootable=false; --require-bootable rejects.

## Verified

Full Trinitas make check runs host regression, ASan/UBSan with leak detection,
and actual native compiler/assembler/linker/VM checks; it includes all original
kinit suites. Current milestone log: build/continue-check.log; per-group logs are in
build/logs/*.log and kinit/build/logs. Targeted runs support --group selections.

Host unit groups: program/runtime/entry/executor/application/boot plus the four
original Trinitas groups; original kinit has five additional preserved groups.
The executor has injected failure vectors and a real host pipeline/failed-exec
integration. Host integration retains all19 applets, system queries, rootfs,
shell pipelines and explicit unavailable/denied control and login results.
The matching ASan/UBSan suites keep leak detection enabled outside ptrace.
These are host reference results, not native Linux execution.

Native VM groups: ten Trinitas harnesses (the six new program/runtime/entry/
executor/application/boot groups and four original groups), plus four preserved
kinit harnesses. Each executes at1000000 and3812798743493:28 successful runs halt
with r0=42 using the existing one-million-step budget and stack5900. No compiler,
image, stack or VM limits were raised. Native result manifests include current
source hashes; per-group outputs live in build/native/*/test.log and
kinit/build/native/*.log. The entry fixture passes relocated argc/argv/envp
through assembly into C; the combined program fixture executes utility dispatch
with short-write handling and actual status propagation. These are standalone
VM fixtures, not Linux executables or installed rootfs programs.

Rootfs tests compare repeated archive/manifest output, independently parse newc,
check epoch/ownership/permissions and locked credentials, reject external field
overflow and bootable requests, and verify absence of host/native test programs.
make rootfs emits build/rootfs, build/initramfs.cpio, build/rootfs-manifest.json.

## Remaining kernel dependencies and exact next steps

1. Freeze native Linux executable entry/argv/envp, trap register/error conventions
   and native records for fd/process/wait/signals/clocks/stat/directories/mounts,
   sockets/credentials and reboot. Declared syscall numbers are not proof.
   Existing simulation execve/pipe/dup success placeholders cannot validate this.
2. Implement klibc native syscall/entry adapters against real verified interfaces.
   Add native executable frontends for shell, utilities, fetch, ctl and login;
   runtime/entry/utility/executor modules now generate native code without host
   runtime calls. Verified loader/transport bindings and remaining native OS
   frontend wiring are still required.
3. Connect kinit PID1 console/mount/process/orphan-reaping event loop and native
   shell executor; test real fork/exec/pipes/redirection under upstream Linux.
4. Implement authenticated service IPC dispatch/responses, persistent enable/reload,
   output capture/log storage and real emergency/rescue/shutdown behavior.
5. Add secure authentication/credential transition backend before any klogin shell
   session. Define a checked native Linux payload manifest for packaging, then
   install verified executables and /init and demonstrate an actual native boot.

Native Linux syscall/loader adapters, secure login, executable installation and
final boot remain unimplemented/blocked. Native C-call frontend/runtime/execution
logic is implemented and tested, with no claim of a Linux trap or initial stack.
The build and artifacts report these boundaries explicitly. See docs/architecture.md, docs/rootfs.md and kinit/docs/platform.md.

Exact current kernel handoff: [docs/kernel-handoff.md](docs/kernel-handoff.md).
No linux/, core/, parent tools/, compiler, assembler or linker files were edited.
