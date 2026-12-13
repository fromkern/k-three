<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Trinitas checkpoint — 2026-12-13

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
  adapter. Relocated native tool paths fixed. kctl shares the existing source
  and codec; host requests return3 while transport is unavailable.
- klibc: native-cell memory/string primitives, checked signed T27 decimal codec,
  64-block first-fit reusable arena with split/coalescing, calloc/realloc,
  allocation/overflow failure handling, short-I/O callback wrappers, supplied
  startup/environment validation. Native transport returns abstract ENOSYS;
  no guessed kernel trap numbers or Linux startup stack are invented.
- ksh: bounded native parser and environment; quote/escape/variable/status
  expansion, pipes, list/script foundations and redirection plans. Real host
  fork/execve/pipe/open/dup/wait execution, PATH lookup, scripts, cd/pwd,
  assignment/export/unset/exit and status builtins. Four-command plans,
  eight environment entries, twelve arguments per command. Unsupported POSIX
  syntax, resource limits and snapshot semantics documented in ksh/docs/README.md.
- kutils: all19 requested commands in a host multicall implementation, command
  links generated in build/host/bin. Native callback-driven cat/head/tail,
  literal-grep and wc algorithms; checked T27 counts, bounded line/tail storage,
  real I/O errors. Options/compatibility limits documented in kutils/docs.md.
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
kinit suites. Final logs are build/check.log, build/logs/*.log and kinit/build/logs.

Host unit groups: klibc, ksh parser, kutils streams, klogin accounts; original
kinit has five additional groups. Host integration checks real shell execution,
all19 applets, actual kernel/system data, deterministic newc packaging, and
shell-to-multicall pipelines. kctl unavailable and klogin denied return codes are
verified. The complete corresponding sanitizer suites pass outside ptrace.
Leak detection is enabled, not suppressed. These are host reference results.

Native VM groups: klibc, ksh parser, kutils stream algorithms, klogin account
parser and four original kinit harness groups. Each executes at bases1000000
and3812798743493 with default one-million-step budget and stack5900:16 successful
runs halt with r0=42. No VM/compiler/image limits are increased. The shell uses
four-command/eight-variable fixed tables and utilities use a4374-character tail
ring to fit the actual compiler's per-array capacity. Native source hashes and
results are recorded in build/native/results.json; command output in
build/native/*/test.log and kinit/build/native/*.log. These are freestanding
native algorithms, not Linux userspace, process execution or boot evidence.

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
   core modules already generate native K3O/VM code without host runtime calls.
3. Connect kinit PID1 console/mount/process/orphan-reaping event loop and native
   shell executor; test real fork/exec/pipes/redirection under upstream Linux.
4. Implement authenticated service IPC dispatch/responses, persistent enable/reload,
   output capture/log storage and real emergency/rescue/shutdown behavior.
5. Add secure authentication/credential transition backend before any klogin shell
   session. Define a checked native Linux payload manifest for packaging, then
   install verified executables and /init and demonstrate an actual native boot.

Native Linux OS frontends, secure login, executable installation and final boot
remain unimplemented/blocked. The build and artifacts report these boundaries
explicitly. See docs/architecture.md, docs/rootfs.md and kinit/docs/platform.md.
