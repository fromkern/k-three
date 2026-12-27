<!-- SPDX-License-Identifier: EUPL-1.2 -->
# kfetch

Run `kfetch` at the Trinitas `ksh$ ` prompt for a color report with a K3
logo. Use `kfetch --plain` for text alone. A nonempty `NO_COLOR` or
`TERM=dumb` also selects plain output. Use `kfetch --help` for usage.

The [Linux console](../docs/linux-console.md) links the command into PID 1.
It reads the guest's `/etc/os-release` and calls Linux through
[klibc](../klibc/include/trlinux.h). Each invocation collects fresh data.

| Field | Source and units |
|---|---|
| OS | Printable `NAME` in the first 512 cells of the guest file, up to 64 characters |
| Kernel, Machine | Linux `uname` system name, release and machine |
| Shell | ksh and its Linux PID from `getpid` |
| Uptime | Guest boot time elapsed from `sysinfo`, rounded up to seconds |
| Tasks | Linux thread count, including kernel threads |
| Memory | Used / total managed T27 cells, computed from `totalram`, `freeram` and `mem_unit` |
| Load | Linux 1, 5 and 15 minute averages, divided by 65536 and truncated to two decimals |

Used memory includes caches. The kernel reserves part of the RAM bank
before adding pages to the allocator. K3VM's host memory budget is separate.
A failed query or I/O error returns status 1. Invalid options return 2.

The [boot test](../../tests/test_trinitas_boot.py) checks the UART report
against the boot banner and memory geometry, and traces the Linux calls
using the kernel and user link maps.

The separate POSIX host reference in `src/host_main.c` uses host uname,
procfs and sysconf. It reports host page storage in octets and is tested
by `kutils/tests/test_host.py`.
