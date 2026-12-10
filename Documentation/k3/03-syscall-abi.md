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
images. Linux-related headers/assembly use a separate syscall numbering scheme;
they are preliminary and must not be treated as this ABI or a stable Linux ABI.
