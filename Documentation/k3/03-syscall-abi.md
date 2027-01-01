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
| 2 | fork | | | |
| 3 | read | descriptor | buffer | count in cells |
| 4 | write | descriptor | buffer | count in cells |
| 5 | open | path | Linux open flags | creation mode |
| 6 | close | descriptor | | |
| 7 | waitpid | PID or group selector | status pointer or null | native wait options |
| 10 | unlink | path | | |
| 11 | execve | path | argv | envp |
| 12 | chdir | path | | |
| 20 | getpid | | | |
| 38 | rename | old path | new path | |
| 39 | mkdir | path | mode | |
| 40 | rmdir | path | | |
| 41 | dup | descriptor | | |
| 42 | pipe | pointer to two descriptors | | |
| 54 | ioctl | descriptor | request | argument or user address |
| 64 | getppid | | | |
| 85 | readlink | path | output buffer | capacity in cells |
| 93 | ftruncate | descriptor | signed length in cells | |
| 116 | sysinfo | writable 14-cell buffer | | |
| 120 | clone | Linux clone selectors and signal | child SP or zero | optional k3_clone_tail pointer |
| 122 | uname | writable 390-cell buffer | | |
| 192 | pipe2 | pointer to two descriptors | Linux open flags | |
| 193 | dup3 | old descriptor | new descriptor | flags |
| 194 | getcwd | path buffer | capacity in cells | |
| 195 | getdents | descriptor | record buffer | capacity in cells |
| 196 | statx | directory descriptor | path | pointer to three argument cells |
| 197 | utimensat | directory descriptor | path | pointer to two argument cells |
| 205 | k3_hwprobe | writable record | record size in cells | |
| 206 | k3_activity | writable record | record size in cells | first process index |

These are the calls used by the Trinitas console profile. See the
[native dispatcher](../../linux/arch/k3/kernel/sys_k3.c),
[system query overlay](../../linux/native/patches/0417-native-system-queries.patch),
[directory overlay](../../linux/native/patches/0418-native-directory-syscalls.patch),
[K3 hardware query](../../linux/native/patches/0419-native-hwprobe.patch)
[file operations](../../linux/native/patches/0420-native-file-syscalls.patch)
and [process syscalls](../../linux/native/patches/0430-native-process-syscalls.patch)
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

The initramfs profile exposes [`k3_activity`](../../linux/arch/k3/include/uapi/asm/k3_activity.h)
to callers with `CAP_SYS_PTRACE`. Its 221 cells contain three cumulative CPU
time counters in milliseconds, the visible process count, the returned row
count and up to twelve rows of PID, Linux state and 16 name cells. Pass the
zero-based process offset in r4. The UP kernel snapshots the 54-trit
nanosecond counters with local IRQs masked. User includes nice, system
includes IRQ and softirq, and idle includes I/O wait. It enumerates process
leaders under RCU before copying the result to the caller. An offset beyond
the list returns zero rows. Process membership can change between reads.
Wrong size or negative offset returns `-EINVAL`, insufficient privilege
`-EPERM`, unrepresentable milliseconds `-EOVERFLOW` and failed copy `-EFAULT`.

The [vector](../../linux/arch/k3/kernel/entry.S) saves the seven general
registers on the trusted kernel stack and records the original mode, SP
and PC in the task's software frame. For a user syscall it redirects
`ERET` to a supervisor continuation in ASID zero. That releases the single
hardware trap context before Linux calls into the scheduler or VFS.
The [return path](../../linux/arch/k3/kernel/user.c) processes pending
rescheduling and resume work. A private supervisor `TRAP #4` at the
verified return site supplies an active context for `ERET` to switch to
the process ASID and user mode. IRQs use the original hardware context
directly. The return path processes pending default signal dispositions
and Linux restart codes. Installing user handlers and restoring a user
signal frame remain unsupported.

## Process ABI in the T27X profile

* `fork` returns the child's PID to the parent and zero to the child at
  the same post-TRAP PC. Linux duplicates the files table and holds the
  executable reference. Each private mm gets its own ASID, writable pages
  and stack. The guard remains unmapped. RX pages use page references.
* `execve` replaces the current user frame on success. It enters the
  program with its new argc in r0 and both terminated pointer vectors.
  A failed path lookup returns a negative errno in the old address space.
* `waitpid` calls Linux wait4 without rusage. Options use the native
  Boolean trits in the patched linux/wait.h. Status retains the Linux
  numeric representation. For a normal exit the code is status / 256
  modulo 256. The low seven bits encode a terminating signal.
* `dup` uses Linux's lowest unused descriptor and shares the open file
  description. The console saves a builtin's original descriptors with
  `dup`, installs open files with `dup3` and closes temporary descriptors.
  Linux handles truncation and append through numeric O_TRUNC (512)
  and O_APPEND (1024) selectors. Stream lengths remain T27 cell counts.
* The legacy clone selector uses the Linux numeric flag field with the
  exit signal in the low octet. Shared VM without a supplied stack
  requires CLONE_VFORK. CLONE_THREAD and CLONE_SETTLS are unsupported.
  A null tail supplies zero arguments. See
  [the native tail records](../../linux/arch/k3/include/uapi/asm/k3_process.h)
  for clone, prctl, clock_nanosleep and reboot.
* The dispatcher also covers credentials, process groups, priorities,
  scheduling queries, pause, thread-directed signals, sync, brk, clock
  queries and sleep. Readahead takes a pointer to the signed 54-trit
  offset in r2. The NOMMU break is bounded by the mapped final data page.
* The raw UART uses Linux ioctl through the VFS. `K3_TIOCSPGRP` and
  `K3_TIOCGPGRP` take a pointer to a single native process group ID.
  Only PID 1 can select an existing group in its session. The driver
  holds a reference to the group until the next handoff. Before the
  first handoff the reported group is zero.
* During foreground work, timer IRQ 0 and console reads poll the UART.
  Ctrl-C sends SIGINT to the foreground group. Ctrl-Z and a background
  read send SIGSTOP to the affected group. Linux treats children of
  global init as orphaned for job control and discards default SIGTSTP
  and SIGTTIN in such groups. The driver restarts interrupted reads
  after SIGCONT. This UP console has no general TTY line discipline.
* K3 uptime uses the kernel monotonic clock in milliseconds. Halt goes
  through Linux reboot permission checks. LED writes, display flush and
  disk transfers require CAP_SYS_RAWIO. Disk transfers take a sector in
  r1, a pointer to 16 cells in r2 and read (1) or write (2) in r4.
  Only the kernel's transfer buffer is passed to the device.
  Raw transfers return `-EBUSY` while a persistent disk is attached.
  Use ordinary Linux file operations under [`/data`](38-t27fs.md) instead.
* With the current configuration mbind, get_mempolicy and set_mempolicy
  lack a NUMA provider. The block subsystem providing ioprio_get and
  ioprio_set is disabled. k3_entropy has no hardware entropy source.
  All six return `-ENOSYS`. The VM xorshift registers do not supply
  hardware entropy.

After a full Kbuild link, run
`python3 tests/test_linux_syscalls.py --workdir build/trinity/final`.
It checks selector agreement, the native switch and the syscall
relocations in `sys_k3.o` against strong text symbols in both link maps.
Some selectors share an implementation and others use K3 helpers.
This is a link audit. The separate [console tests](36-trinitas-linux.md)
exercise a subset of the calls from guest user mode.
