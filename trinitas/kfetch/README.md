<!-- SPDX-License-Identifier: EUPL-1.2 -->
# kfetch

Run `kfetch` at the Trinitas `ksh$ ` prompt for a color report with Tux.
Use `kfetch --full` for the hostname, kernel build, page size, timer and
memory breakdown. Add `--plain` to either command for text alone.
A nonempty `NO_COLOR` or `TERM=dumb` also selects plain output.

The [Linux console](../docs/linux-console.md) links the command into PID 1.
It reads the guest's `/etc/os-release` and calls Linux through
[klibc](../klibc/include/trlinux.h). Each invocation collects fresh data.

| Field | Source and units |
|---|---|
| OS | Printable `NAME` in the first 512 cells of the guest file, up to 64 characters |
| Kernel, Machine, Hostname, Build | Linux `uname` system name, release, machine, nodename and version |
| CPU, ABI | K3 processor model, online CPU count, registers and trits per word from `k3_hwprobe` |
| Page, Timer | T27 cells per page, guest ticks per second and fetched instructions per tick |
| Shell | ksh and its Linux PID from `getpid` |
| Terminal | The shell's `TERM` setting |
| Uptime | Guest boot time elapsed from `sysinfo`, rounded up to seconds |
| Tasks | Linux thread count, including kernel threads |
| Memory, Swap | Used / total in T27 cells and whole percentage used, or disabled if total swap is zero |
| Free, Shared, Buffers | Linux `sysinfo` counts multiplied by `mem_unit` |
| Load | Linux 1, 5 and 15 minute averages, divided by 65536 and truncated to two decimals |

Used memory includes caches. The kernel reserves part of the RAM bank
before adding pages to the allocator. K3VM's host memory budget is separate.
The [K3 hardware query](../../Documentation/k3/03-syscall-abi.md) describes
the guest CPU. The timer reports the kernel tick rate. A failed query or
I/O error returns status 1. Invalid options return 2.

The [boot test](../../tests/test_trinitas_boot.py) checks the UART report
against the boot banner and memory geometry, and traces the Linux calls
using the kernel and user link maps.

The separate POSIX host reference in `src/host_main.c` uses host uname,
procfs and sysconf. It reports host page storage in octets and is tested
by `kutils/tests/test_host.py`.

The [Linux logo](include/linux_logo.h) preserves the artwork and colors
from [Fastfetch 2.72.0](https://github.com/fastfetch-cli/fastfetch/tree/2.72.0).
The header includes the original MIT notice. The console has no runtime
dependency on Fastfetch.
