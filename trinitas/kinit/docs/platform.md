<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Linux integration contract and audit

See the [Linux service contract](../../docs/linux-services.md) for the
supervisor, delegated UART, control transport and current limitations.

The [Linux console profile](../../docs/linux-console.md) now implements
PID 1 startup, interactive I/O and in-process command execution. The
following baseline predates the native loader and syscall dispatcher.

Audit baseline: parent main, 2026-12-13; sources are concurrently changing.
No kernel, compiler, assembler, linker, old userspace demo or shared build file
is modified by this component. This directory is inside the parent Git repository.

## Existing implementation

- `userspace/kinit.c` and `kbox.c` include `include/k3libc.h`, access privileged
  UART/timer/RNG/disk/LED/halt MMIO, and run an in-process command interpreter.
  Their mount/service banners do not correspond to syscalls. `uname` and `free`
  report constants, including obsolete 9-trit/6561-word machine information.
- `userspace/kinit.s` is generated historical demo code with the same behavior.
  `userspace/init.s` prints mount messages, invokes host SYS_EXEC (a synchronous
  VM image operation), then exits. This is neither fork/exec nor PID 1 supervision.
- `userspace/sh.c` has the same direct hardware dependency and historical machine
  constants. `include/k3libc.h` has an unchecked bump allocator, no reclamation,
  and privileged drivers; it is deliberately not linked into this implementation.
- `Documentation/k3/07-userspace-init.md` already identifies these demonstrations.
  They remain untouched to preserve existing examples and pending licensing edits.
- `LINUX_PROGRESS.md` reports no linked upstream vmlinux or native Linux boot.
  The newer worktree includes further concurrent native overlays; selected
  component compilation does not establish boot or userspace process execution.
- `linux/arch/k3/kernel/sys_k3.c` is host simulation C. Its execve path returns
  zero without executable loading; pipe returns constant descriptors 3/4;
  dup3 returns its requested descriptor without a descriptor table operation.
  Several credential/scheduler calls also return constant success. It cannot
  validate this service manager. `__NR_*` declarations are not capability proof.
- `linux/arch/k3/kernel/entry.S` dispatches basic demonstration operations using
  saved r0, whereas VM host `TRAP #code` uses the immediate code and r0..r2
  arguments. Neither path is a frozen upstream Linux userspace ABI.

## Native compiler and representation

The implementation follows t27-word-v1: signed word range
[-3812798742493,3812798742493], all 3^27 pointer encodings, native word character
storage. No host size, shift, bit mask, packed struct, fixed-width binary IPC
record, truncated pointer or privileged MMIO is used by the portable core.
Three-state Enabled is -1 unspecified, 0 disabled, +1 enabled; explicit target
pull-in is separate from enablement. Lifecycles retain seven distinct states.

Core headers need no libc. Modules use scalar returns and pointer outputs,
fixed arrays, explicit field initialization and function callbacks. This avoids
unsupported aggregate ABI, union initialization, allocator and OS/libc calls.
Host files use POSIX headers only under src/platform or command frontends;
they are not passed off as native implementations.

Native harnesses are separately compiled through k3native/k3cc, assembled to
K3O by k3asm and linked by k3ld. VM code is placed at a low and high full-width
base. Stack 5900 uses already mapped low memory below privileged MMIO;
`--stack` at a high address maps only one page, too small for bounded graph
scratch space. The VM's default one-million instruction budget is retained.
These are standalone algorithm executions in the VM, not userspace under Linux.

## Required kernel/userspace interfaces

Before building `/sbin/kinit`, freeze and implement the following contract.
No syscall numbers or success stubs are invented here.

| Interface | Required result/semantics |
| --- | --- |
| entry and getpid | Native executable loader, argv/envp word arrays, native initial stack; getpid must return real 1 for init |
| errors | Stable native negative errno convention, full-width arguments/results, documented register preservation |
| open/read/write/close | Real descriptors, short I/O and EINTR; console open failures distinguishable |
| dup and session control | Populate descriptors 0/1/2; setsid and controlling-terminal operation; CLOEXEC |
| filesystem setup | mkdir, stat, mount with type/source/options and EBUSY verification; proc, sysfs, devtmpfs, tmpfs |
| process creation | fork or clone with documented memory sharing; execve truly replaces image or returns error; CLOEXEC error pipe |
| reaping | waitpid(-1, WNOHANG), native status layout, orphan adoption by init, no synthetic task table |
| signals | sigaction, mask/pending delivery, kill, atomic wait/poll; inherited disposition reset before exec |
| monotonic clock | clock_gettime(CLOCK_MONOTONIC), native timespec sec/nsec contract, checked conversion to ms |
| shutdown | sync, reboot/poweroff with documented authorization and arguments; failure returns to supervision |
| local IPC | AF_UNIX stream or sequenced packets, bounded framing, accept/poll and trusted peer UID credentials |
| storage | writable files, checked write/fsync/rename/unlink for bounded log rotation and enablement persistence |
| device coordination | devtmpfs and actual uevent/device manager readiness; never userspace MMIO probing |

The exact native layouts for signal sets/actions, wait status, timespec, mount
arguments, socket addresses/credentials and executable entry must be specified
with the kernel team before bindings are written. Host binary layouts cannot
be copied. Native ELF transport is not by itself a Linux executable ABI.

Once available, implement a native platform adapter, console and mount setup,
PID 1 event loop, authenticated IPC server and kctl transport, rescue child
management, then package verified native images into an initramfs. Test an
upstream Linux boot and process reaping separately. Until then `kinit-check`
only validates plans and kctl explicitly returns unavailable. No install or
initramfs target packages test harnesses as an init binary.

## Host process reference

`src/platform/host_process.c` uses real host fork/execve/waitpid/kill and a private
CLOEXEC error pipe, so loading failure is distinguishable from child exit127.
It resets relevant signal dispositions and supplies a minimal environment.
Its timestamp is real CLOCK_MONOTONIC with T27 bound checks. It neither mounts
filesystems nor reboots the host. It is an independently tested adapter, not a
running PID 1 event loop. Host callbacks and the VM's host syscall path are not
a security sandbox; use trusted code and configuration.
