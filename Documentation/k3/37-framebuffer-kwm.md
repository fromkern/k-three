<!-- SPDX-License-Identifier: EUPL-1.2 -->
# KWM on native Linux

KWM runs as a T27X process under Linux 6.18.67 on K3VM. The guest owns
the window manager, five views, input decoding, fonts and drawing. The Tk
viewer forwards keyboard and pointer events over the UART and displays
completed frames. It has no access to guest paths, tasks or commands.

## Build and open

Follow the [Linux prerequisites](../../linux/README.md#build-and-boot).
Use a new output directory. An older kernel lacks the mask drawing ioctl
and the process snapshot syscall.

```sh
work="$PWD/build/kwm-linux"
JOBS=4 linux/scripts/build-trinitas.sh --vmlinux /path/to/linux-6.18.67 "$work"
make boot-kwm
```

Type `kwm --check` at the guest `ksh$` prompt to exercise readback,
access checks and invalid batches. Then run `kwm`. The viewer opens on
the first frame. It requires a graphical Linux session and Python Tk.
The launcher uses `build/kwm-linux` when its kernel image is present and
otherwise uses `build/trinity/final`. Override the directory with
`VMLINUX_WORK=/path/to/work`. The default is 486×324. For 324×216 run
`make boot-kwm KWM_WIDE=0`. For a fixed integer scale, use
`python3 tools/k3display.py --wide --scale 3 "$work/out/vmlinux.k3b"`.
The image boots with the existing 128 MiB VM allocation limit. Closing
the last window returns to the UART. Ctrl-] stops the VM and discards
the RAM filesystem.

## A short demonstration

Boot before recording. Start with a fresh, wide desktop. Pause briefly
on each result. The terminal and application views preserve state as
you switch between them.

| Approximate time | Guest action |
|---|---|
| 0–7 s | Type `kfetch` and show the CPU, kernel, memory usage and uptime. |
| 7–16 s | Type `cd /etc`, press F2 to split, widen the left tile by dragging the gap, then press F7. Watch a second sample of CPU time and the process list. |
| 16–24 s | Press F8 and click `os-release` for a preview from the Linux filesystem. |
| 24–36 s | Press F9, then type `b1T+11=`. The result is decimal 6, balanced ternary `1T0`. |
| 36–49 s | Press F4 for floating mode, F3 for focus, F4 for tiles and F10 for architecture details alongside the calculator. |

The recorded run lasted 48.8 seconds from first frame to the About and
Calc view. It used scripted UART input and the real scanout timestamps.
Cold boot was outside that interval. Timing depends on the host. The
guest clock advances on instruction ticks.

## Controls

Each of two windows has a terminal, calculator and file browser state.
Select a view in the focused window using the top strip or Alt+1 through
Alt+5. F1, F7, F8, F9 and F10 select Term, Stats, Files, Calc and About
respectively. Use the function keys when the host reserves an Alt chord.

| Action | Keyboard | Pointer |
|---|---|---|
| Open a second window | F2 or Alt+Enter | |
| Switch focus | F3 or Alt+Tab | Click the exposed window |
| Tile or float | F4 or Alt+F | |
| Refresh | F5 or Alt+R | |
| Close | F6 or Alt+Q | Title bar `x` |
| Zoom or restore | F11 or Alt+Z | Title bar `+` or `-` |
| Change width | Alt+minus or Alt+plus | Drag the tile gap or floating lower right corner |
| Change floating height | Alt+J or Alt+K | Drag the lower right corner |
| Move a floating window | | Drag the title bar |

Dragging commits on release. Releasing outside a pressed button cancels
the action. Floating positions survive tiling and zoom. Closing a window
discards its local state.

### Terminal

Use Up and Down for the last nine commands and the unfinished draft.
Left, Right, Home, End, Delete, Backspace and Ctrl-U edit the line.
Page Up and Page Down or the wheel scroll through 6,561 cells of output.
Logical lines wrap again on resize. End returns to the prompt.
`clear`, `help`, `cd`, `pwd` and `exit` run locally. Each terminal saves
its own directory. Input accepts 95 printable ASCII characters and up
to twelve space-separated arguments. Use the UART shell for quoting,
jobs, pipes, redirection and interactive stdin.

The [terminal](../../linux/user/kwm_shell.c) calls Trinitas `kfetch_run`
directly with a window output callback. It still reads `/etc/os-release`,
`uname`, `sysinfo`, `getpid` and `k3_hwprobe` in the guest. The plain
report identifies its calling PID. Try `kfetch --full`.

For external commands KWM forks, connects stdout and stderr to a pipe,
supplies EOF on stdin, executes `/bin/kbox` and waits for the child.
Try `ls -l`, `uname -sr`, `pid`, `free`, `cat`, `mkdir`, `touch`,
`cp`, `mv` and `rm`. The build reuses the Trinitas filesystem applets.
One foreground operation runs at a time. Large external commands can
delay input on the NOMMU guest. KWM has no PTY or independent GUI client
protocol.

### Stats

[Stats](../../linux/user/kwm_info.c) reads the guest's single-CPU
[accounting and process snapshot](03-syscall-abi.md) and `sysinfo`.
The initial CPU percentage covers the accounted time since boot.
Subsequent samples show busy time divided by elapsed accounted time.
The mint section is user time. Cyan includes kernel and interrupt work.
The UART itself polls, so a high kernel share can be real. RAM usage
is total minus free, including caches. The uptime clock shows hours
modulo 100, minutes and seconds.

A focused monitor polls a separate nonblocking guest console descriptor
and sleeps between reads. A sample follows at least 40 guest milliseconds.
The console inherited from the parent keeps its flags. F5 takes a manual
sample. Up, Down, Home and page keys navigate process leaders. A short
window hides cumulative millisecond totals. The privileged snapshot
requires `CAP_SYS_PTRACE`. Errors are shown rather than inferred from
host information.

### Files, Calc and About

* [Files](../../linux/user/kwm_files.c) starts at the terminal's directory.
  Click a row or use Up, Down and Enter. Left or Backspace returns to the
  directory or its parent. Page keys traverse longer directories. F5
  reloads. The browser validates native `getdents` records, checks file
  types via `statx` and previews the first 1,458 cells of regular files.
  Special files and symlinks are excluded. Paths are limited to 255 cells.
  Non-ASCII preview characters appear as dots. File mutations are available
  from the terminal.
* [Calc](../../linux/user/kwm_calc.c) accepts decimal or balanced ternary
  digits. B changes the input radix, T means −1, S changes the sign, C
  clears, and Backspace removes a digit. Both representations stay visible.
  Operators `+`, `-`, `*`, `/` and `%` evaluate left to right. Enter or
  `=` evaluates. Division truncates toward zero. Out-of-range results and
  zero divisors require clearing. Taller windows show all 27 trit positions.
* About combines `uname` and `k3_hwprobe` results with the native architecture,
  T27X format and build tool names. Register and page counts describe
  the guest. The 3^27 address space is sparse.

## Device and transport

The [driver](../../linux/arch/k3/kernel/k3fb.c) registers root-only
`/dev/fb0` at major 29, minor 0. Its [UAPI](../../linux/arch/k3/include/uapi/asm/k3_fb.h)
uses a cell per pixel in row-major order. Palette indices are
`9R + 3G + B` for channels 0 through 2. File positions advance on reads
and writes. Reopen to return to zero. Writes at the end fail with `ENOSPC`.

| Native ioctl | Argument | Action |
|---|---|---|
| `K3FB_INFO` | `struct k3fb_info *` | Get width, height, colors and sink status |
| `K3FB_RECTS` | `struct k3fb_batch *` | Validate and fill 1 to 81 half-open rectangles |
| `K3FB_STAMPS` | `struct k3fb_stamps *` | Validate and apply 1 to 81 transparent 5×7 masks |
| `K3FB_PRESENT` | 0 | Send a complete frame or return `ENODEV` for no sink |

The kernel copies only active records and validates the whole batch
before drawing. Each mask uses seven trits per column. The first three
columns occupy one T27 word and the final two occupy another. The guest
driver uses the rectangle hardware and excludes local IRQs during
controller operations. User access happens outside those critical sections.
Drawing and presenting require write access.

[Device RAM](04-mmio-peripherals.md#graphics-framebuffer) holds 69,984
or 157,464 palette indices. Wide mode adds no full-size guest buffer.
KWM composites fills and ink in layers and presents once per completed
redraw. Editing a terminal line only repaints its prompt. The
[viewer](../../tools/k3display.py) receives whole frames with one octet
per index and maps channel levels to 0, 128 and 255. A black frame hides
the display on exit. The UART carries shortcut prefixes, cursor sequences
and pointer press/release events. Pointer messages use Escape, M or R,
then three decimal digits each for guest x and y.

## Verify a build

Use new capture directories. These tests require no desktop session.

```sh
python3 tests/test_linux_syscalls.py --workdir "$work"
python3 tests/test_kwm_native.py --workdir "$work"
python3 tests/test_kwm.py --out "$work/out" --output "$work/desktop"
python3 tests/test_kwm.py --wide --out "$work/out" --output "$work/showcase"
python3 tests/test_kwm.py --file-ops --out "$work/out" --output "$work/files"
```

The native object test runs the same calculator and editor code at both
T27 pointer polarities with host syscalls disabled. The Linux tests trace
the kernel and KWM entries, challenge command output with fresh input,
decode actual RGB3 pixels and require a clean return to the PID 1 console.
Keep `execution.json`, `guest.stdout`, `instructions.log`, the `.rgb3`
frames and the exact image and maps together.

The file test uses a newly booted RAM filesystem. It creates a unique
directory under `/tmp`, checks file creation, copy, rename and removal,
and compares the browser preview with the contents of `os-release`.

## Wide execution record

The 6.18.67 process image built for the desktop tests contained 3,049,128
cells. Its K3B SHA-256 was
`fdaf2f2628248593aced33b4bc000c717524f22e66c8c57f7ab3fed60edaacc3`.
The wide run traced `fn_start_kernel` at PC 4325732, `fn_k3fb_init` at
4334916 and `fn_kwm_run` at 43098552 in user ASID 5. In two successive
monitor frames the cumulative kernel counter advanced from 990 to 1010
ms and idle plus I/O wait advanced from 120 to 160 ms. These values
describe a single run. The tests use the linked symbols and live readings.

KWM used 53,217 text and read-only cells, plus 27,135 writable cells
before page rounding and the process stack. Linux reported 4,782,969
T27 RAM cells in 6,561 pages, with 129,488,232 of 134,217,728 host bytes
used for VM backing. The hardware pixel array is separate. Scroll rings, directory
pages, previews and command batches are bounded. For the original
324×216 regression the previous renderer used 349 framebuffer ioctls.
The new run used 210, including the extra device checks. The exact
count varies with the text rendered.

## Historical two-terminal build


The development image built with the guest sources in `0e38dcd` contained
2,941,246 cells. Its K3B SHA-256 was
`0125064116a6871147dc7124a636d65e38ad29bb03c5b07d43d9e5b473f6edf2`.
The trace below uses decimal cell addresses from this build.

| Execution point | Mode | ASID | PC | Fetch number |
|---|---|---:|---:|---:|
| `start` | kernel | 0 | 1594323 | 1 |
| `fn_start_kernel` | kernel | 0 | 4312610 | 1416 |
| `fn_k3fb_init` | kernel | 0 | 4321794 | 942254183 |
| `fn_kwm_run` | user | 5 | 43059932 | 1445030982 |

PID 1 also executed code at cell 43059932 in its own address space.
The test identifies KWM's entry between its geometry query and first
drawing ioctl after the second exec. It checks that the query, user
entry and drawing occur in order. The guest returned to the PID 1
console with exit status zero after closing the last window.
