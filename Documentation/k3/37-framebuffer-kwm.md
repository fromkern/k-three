<!-- SPDX-License-Identifier: EUPL-1.2 -->
# KWM and the native Linux framebuffer

KWM runs inside K3VM as a T27X process. It draws two terminal windows,
the panel, glyphs and cursor through Linux `/dev/fb0`. The optional host
viewer scales the pixels and forwards input. It has no window layout,
font or command execution logic.

## Start a session

Use a [full Linux build](../../linux/README.md#build-and-boot) that includes
`out/kwm.map.json`. Older images need a fresh build. From a terminal in
a graphical Linux session with Python Tk installed, run

```sh
make boot-kwm
```

The terminal shows the Linux UART. Wait for the `ksh$` prompt and run

```sh
kwm --check
kwm
```

The first command saves 27 pixels, checks all 27 color values through
separate file descriptors, verifies rejection of invalid operations and
restores the saved pixels. It also works under `make boot-vmlinux` without
a viewer. The second command opens the graphical window on the first
frame. For a different build directory, pass `VMLINUX_WORK=/path/to/work`
to make. The default pixel scale fits the display up to 3×. To choose
a scale from 1 to 6, run the viewer directly.

```sh
python3 tools/k3display.py --scale 4 build/trinity/final/out/vmlinux.k3b
```

## Use the desktop

Try `uname -sr`, `pid`, `free`, `cd /etc`, `pwd` and `cat os-release`.
Use `help` to see common commands. The panel samples the guest CPU word
width, RAM usage and uptime on redraw. The single tiled window also shows
kernel identity, page size, task count and the RGB palette.

| Action | Shortcut | Alternative |
|---|---|---|
| Open a second terminal | Alt+Enter | F2 |
| Change focus | Alt+Tab | F3 or click a window |
| Toggle tiled and floating layouts | Alt+F | F4 |
| Refresh the panel and windows | Alt+R | F5 |
| Close the focused terminal | Alt+Q | F6, `exit` or the title bar close button |

Use the function keys inside the viewer if the host desktop intercepts a
shortcut. In floating mode drag the title bar and release to move a window.
Closing the last terminal returns the UART to PID 1. Ctrl-] stops the VM
and discards the guest RAM filesystem.

Each window keeps its own input, history and current directory. KWM runs
one foreground command at a time. The builtins handle paths and window
state. For external applets the [guest shell](../../linux/user/kwm_shell.c)
forks, connects stdout and stderr to a pipe, executes `/bin/kbox` and
reaps the child. Child stdin receives EOF. Input uses printable ASCII,
up to 95 characters and 12 space-separated arguments. Use the main
`ksh` console for quoting, jobs, pipes and redirects. The current desktop
has no PTY service or protocol for independent graphical clients.

## Native device contract

The [driver](../../linux/arch/k3/kernel/k3fb.c) registers a root-only
character device at major 29, minor 0. Its [T27 UAPI](../../linux/arch/k3/include/uapi/asm/k3_fb.h)
uses a cell per pixel in row-major order, starting at the upper left.
The palette index is `9R + 3G + B` with each channel in 0..2.
The 324×216 image contains 69,984 pixels. Reads and writes advance the
open file position. Reopen to start again at pixel zero. Writes at the
end of the device fail with `ENOSPC`.

| Native ioctl | Argument | Behavior |
|---|---|---|
| `K3FB_INFO` | Pointer to `struct k3fb_info` | Width, height, palette size and sink status |
| `K3FB_RECTS` | Pointer to a complete `struct k3fb_batch` | Validate 1 to 81 rectangles before applying them in order |
| `K3FB_PRESENT` | 0 | Send the current display to the viewer, with `ENODEV` for an absent sink |

Drawing and presenting require write access. Rectangle bounds are
half-open. The driver protects the controller with local IRQ exclusion
on the single CPU. It copies user data outside those critical sections.
The generic binary fbdev ioctl layout and direct user mappings are
unsupported.

At the [MMIO boundary](04-mmio-peripherals.md#graphics-framebuffer)
the VM passes one octet per palette index to an inherited descriptor.
The [viewer](../../tools/k3display.py) maps channel values to 0, 128 and
255 and displays the finished frame. KWM sends black on shutdown to
hide the viewer. Keyboard and pointer events travel over the UART.
An Escape prefix introduces a shortcut. Mouse press and release use
Escape followed by `M` or `R`, then three decimal digits for each of
x and y in guest coordinates.

## Validate the image

Keep the image and its maps together and unchanged throughout the run.
Use a fresh capture directory. The test supplies a pipe for the real VM
frame output and requires no desktop session.

```sh
python3 tests/test_kwm.py --out build/trinity/final/out --output build/kwm-capture
```

The test compares Kbuild symbols with the trace, verifies the user-mode
KWM entry and checks the pixels for a fresh `echo` challenge and the
Linux release. It exercises window focus, directory isolation, layout,
dragging, close cancellation and return to `ksh`. Inspect `execution.json`,
`instructions.log`, `guest.stdout` and the raw `.rgb3` frames together.

## Execution record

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
