# Host syscall ABI

`TRAP #code` invokes `k3_host_syscall` only when no guest vector takes precedence.
Codes 0..39 and exact argument descriptions are in [core/syscall.h](../../core/syscall.h).
Arguments normally occupy r0..r2; results use r0 and sometimes r1. r3..r7 are
preserved except DATETIME (29), which returns year/month/day/hour/minute/second
in r0..r5. Strings and buffers use full-width logical **word** pointers, one byte per word.

| Codes | Services |
|---|---|
| 0 | Halt the guest |
| 1..8 | Console character, numeric, string, trit and buffer I/O |
| 9..10 | Noncryptographic pseudorandom word/trit |
| 11..16 | Host fopen/close/read/write/seek/remove |
| 17..23 | Time, sleep, ANSI terminal, key polling, memory size, instruction count |
| 24..25 | stderr character/string |
| 26 | Run child guest image from host path |
| 27..32 | Colored trits, host metadata, datetime, metrics, info/help |
| 33..35 | Terminal VRAM rendering, desktop UI, raw mode |
| 36..38 | Host rename, size and existence |
| 39 | Sparse host-managed bank switching |

TIME and INSN_COUNT retain a legacy two-tryte interface. Each unsigned base-19683
limb is independently encoded into [-9841,9841]; decode a negative limb by adding
19683, then combine `low + 19683*high`. This is not a signed balanced 18-trit
integer. Syscalls wrap the high limb; some MMIO counters saturate it instead.
A future ABI should reconcile these conventions explicitly.

The VM CLI's halt exit status is zero; SYS_EXIT's r0 is not propagated as a host
process exit code. SYS_EXEC reports child execution status rather than a POSIX
process abstraction. An instruction budget cannot interrupt host I/O/sleep.

Filesystem calls operate with the invoking host user's permissions. Absolute
paths, traversal, file replacement and deletion are not sandboxed. Descriptor,
and timer state is global to the host process; bank ownership is now per VM
and uses the MMU. Do not execute untrusted
images.

## Native Linux entry and syscalls

The experimental T27 Linux port uses a separate ABI. Its supervisor installs
`kernel_trap_entry` before entering Linux. The VM routes every explicit trap
to that vector, even if a host callback exists. With `--uart-terminal` the
VM disables host syscall callbacks altogether.

At first entry, r0 holds argc, r1 points to argv and r2 points to envp.
Both vectors end in a null pointer. Each string ends in a zero character
cell. Registers r3 through r6 start at zero. The downward user stack in r7
starts at the argv vector, so the first push stores below the vectors.
Pointers, vector slots and character cells each occupy one 27-trit word.

Issue `TRAP #0` with the Linux selector in r0, then arguments in r1, r2 and
r4 in that order. This keeps r3 available as the C frame pointer. A returning
call replaces r0 with the result or a negative errno and preserves r1 through
r7. An unknown selector or a different explicit user trap returns `-ENOSYS`.

| Selector | Call | r1 | r2 | r4 |
|---|---|---|---|---|
| 1 | exit | status | | |
| 3 | read | descriptor | buffer | count in cells |
| 4 | write | descriptor | buffer | count in cells |
| 5 | open | path | Linux open flags | creation mode |
| 6 | close | descriptor | | |
| 10 | unlink | path | | |
| 12 | chdir | path | | |
| 20 | getpid | | | |
| 38 | rename | old path | new path | |
| 39 | mkdir | path | mode | |
| 40 | rmdir | path | | |
| 85 | readlink | path | output buffer | capacity in cells |
| 93 | ftruncate | descriptor | signed length in cells | |
| 116 | sysinfo | writable 14-cell buffer | | |
| 122 | uname | writable 390-cell buffer | | |
| 194 | getcwd | path buffer | capacity in cells | |
| 195 | getdents | descriptor | record buffer | capacity in cells |
| 196 | statx | directory descriptor | path | pointer to three argument cells |
| 197 | utimensat | directory descriptor | path | pointer to two argument cells |
| 205 | k3_hwprobe | writable record | record size in cells | |

These are the calls used by the Trinitas console profile. See the
[native dispatcher](../../linux/arch/k3/kernel/sys_k3.c),
[system query overlay](../../linux/native/patches/0417-native-system-queries.patch),
[directory overlay](../../linux/native/patches/0418-native-directory-syscalls.patch),
[K3 hardware query](../../linux/native/patches/0419-native-hwprobe.patch)
and [file operations](../../linux/native/patches/0420-native-file-syscalls.patch)
for routed selectors. A number in the UAPI header alone does not establish support.

For `statx` and `utimensat`, the dispatcher copies the remaining
[arguments](../../linux/arch/k3/include/uapi/asm/k3_files.h) from user
memory once. Each pointer and scalar occupies one native cell. The
`statx` record contains flags, mask and a user output pointer. Its result
uses Linux's explicit 256-octet statx layout with one octet per cell.
The [klibc decoder](../../trinitas/klibc/src/stat.c) checks the result mask
and preserves all eight octets of each inode, size and seconds field.
The `utimensat` record contains a times pointer and flags. Trinitas passes
a null times pointer to request Linux's current access and modification
times. The syscall arguments retain the full T27 pointer range.

The [directory UAPI](../../linux/arch/k3/include/uapi/asm/k3_directory.h)
allocates K3 selectors 12, 194 and 195. `chdir` changes the calling task's
working directory and returns zero. `getcwd` returns the length including
the terminating cell. `getdents` returns a count of cells, zero at EOF or a
negative errno. Each record starts with the inode number, opaque offset
cookie and record length, one cell each. The name starts at cell 3 and
ends in NUL before the final type cell. Advance by the record length.

`uname` and `sysinfo` return zero on success. `uname` writes six 65-cell strings in
the order sysname, nodename, release, version, machine and domainname.
`sysinfo` writes uptime in seconds, the three load averages (65536 units
per task), total/free/shared/buffer RAM, total/free swap, thread count,
total/free high memory and the number of cells per memory unit. Each
field occupies one cell. Multiply memory counts by the returned unit.
The [klibc declarations](../../trinitas/klibc/include/trlinux.h) describe
these native layouts.

`k3_hwprobe` is a K3-specific Linux syscall. Pass the exact size of
[`struct k3_hwprobe_v1`](../../linux/arch/k3/include/uapi/asm/k3_hwprobe.h)
in r2 (38 cells). A successful call returns zero and writes a 32-cell
NUL-terminated CPU model followed by six scalars. These give the number
of CPUs Linux has online, trits per word, register count, cells per page,
kernel ticks per guest second and VM instructions per tick. Model and
register geometry come from the K3 processor definition. The timer
settings describe guest time and cannot measure host CPU frequency.
The kernel returns `-EINVAL` for an unsupported size and `-EFAULT` on a
failed copy to the caller.

The [vector](../../linux/arch/k3/kernel/entry.S) saves the seven general
registers on the trusted kernel stack and records the original mode, SP
and PC in the task's software frame. For a user syscall it redirects
`ERET` to a supervisor continuation in ASID zero. That releases the single
hardware trap context before Linux calls into the scheduler or VFS.
The [return path](../../linux/arch/k3/kernel/user.c) processes pending
rescheduling and resume work. A private supervisor `TRAP #4` at the
verified return site supplies an active context for `ERET` to switch to
the process ASID and user mode. IRQs use the original hardware context
directly. This path does not yet implement user signal delivery or fork.
