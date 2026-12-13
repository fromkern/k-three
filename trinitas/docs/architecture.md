<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Native model and integration boundaries

Trinitas uses the existing t27-word-v1 ABI: each scalar, character and pointer
occupies one logical native word; signed words range symmetrically from
-3812798742493 to3812798742493. Ordinary characters use native nine-trit value
conversion in one word cell. Pointer representation covers all3^27 addresses;
negative encoded pointers are valid. Page size729 is not a binary power-of-two.
The code uses no binary native mask, eight-bit character assumption or narrowed
pointer protocol. Fixed buffers and checked arithmetic make resource limits
explicit. klibc is a minimal native runtime, not a conforming ISO/POSIX libc.

Portable sources live in each component's src directory with no system headers.
Sources named host_main.c and kinit/src/platform/host_process.c use the host's
POSIX ABI and libc and are explicitly excluded from native builds. Native
harnesses are genuine k3cc-generated instructions linked through native K3O;
these are algorithm verification executables, never Linux programs or /init.
No guessed Linux trap wrappers or privileged userspace MMIO are introduced.

klibc provides checked runtime primitives. Higher components currently retain
small standalone implementations to keep native tests independently bounded;
link-time deduplication and broader standard-library coverage can follow a frozen
native syscall/entry ABI. Native startup currently validates caller-supplied
argc/argv/envp; it does not invent an initial Linux stack or syscall entry.
Native I/O reports unavailable, while callback interfaces permit testing of short
transfers and real adapter failures without printing false success.

Host file and console I/O use host octets only at the host adapter boundary.
The rootfs packager emits external UTF-8 text and Linux newc octet fields using
explicit host serialization. Its hexadecimal u32 fields, four-octet alignment
and binary file modes describe that external format, not native cell layout.
Native Linux executable transport/loader compatibility must be verified before
any program is installed into a bootable image.

The parent audit remains applicable: kernel/entry.S, VM host TRAP #code and the
host simulation syscall dispatcher are different preliminary paths. Declared
syscall numbers are not evidence of real process or descriptor operations.
The existing host simulation has constant-success execve/pipe/dup paths; it
cannot validate native userspace. See kinit/docs/platform.md for exact required
interfaces and the parent Documentation/k3 native ABI/toolchain references.

Native Linux requires agreed entry/argv/envp and error/register contracts; real
open/read/write/close/dup; fork/clone/execve/waitpid; signals and atomic wait;
monotonic clocks; directory/stat/mkdir/unlink/rename; mount and console/session
control; trusted local IPC peer credentials; uid/gid/group changes; sync/reboot;
and native UAPI records for all those operations. kfetch needs real uname,
sysinfo/procfs and available clock queries. Login additionally requires secure
credential storage, verified authentication, console ownership and secret handling.
Until provided, those facilities are explicitly unavailable. No kernel patches
or shared toolchain changes are made to conceal that boundary.
