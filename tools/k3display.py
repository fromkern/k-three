#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Linux terminal and pixel sink for K3VM. Guest code owns all rendering."""
import argparse
from contextlib import nullcontext
import os
from pathlib import Path
import signal
import subprocess
import sys
import termios

WIDTH, HEIGHT = 324, 216
FRAME = WIDTH * HEIGHT
WIDE = (486, 324)
LEVELS = (0, 128, 255)
PALETTE = [bytes((r, g, b)) for r in LEVELS for g in LEVELS for b in LEVELS]
VALID = bytes(range(len(PALETTE)))
CHANNELS = tuple(bytes(color[i] for color in PALETTE).ljust(256, b'\0') for i in range(3))


def default_scale(width, height, size=(WIDTH, HEIGHT)):
    # Leave space for the window frame and desktop panel.
    return max(1, min(3, (width - 16) // size[0], (height - 64) // size[1]))


def ppm(pixels, size=(WIDTH, HEIGHT)):
    if len(pixels) != size[0] * size[1] or pixels.translate(None, VALID):
        raise ValueError('invalid K3 framebuffer')
    rgb = bytearray(3 * len(pixels))
    for i, table in enumerate(CHANNELS):
        rgb[i::3] = pixels.translate(table)
    return b'P6\n%d %d\n255\n' % size + rgb


def changed_rows(previous, frame, width):
    """Return the half-open scanline range that needs a new Tk upload."""
    if width <= 0 or not frame or len(frame) % width or (
            previous is not None and len(previous) != len(frame)):
        raise ValueError('invalid scanline geometry')
    if previous == frame:
        return 0, 0
    start, end = 0, len(frame)
    if previous is not None:
        while previous[start:start+width] == frame[start:start+width]:
            start += width
        while previous[end-width:end] == frame[end-width:end]:
            end -= width
    return start // width, end // width


def keysym(sym, char, alt):
    shortcuts = {'F2': b'\x1b\r', 'F3': b'\x1b\t', 'F4': b'\x1bf',
                 'F5': b'\x1br', 'F6': b'\x1bq'}
    shortcuts.update({'F1': b'\x1b1', 'F7': b'\x1b2', 'F8': b'\x1b3',
                      'F9': b'\x1b4', 'F10': b'\x1b5', 'F11': b'\x1bz', 'F12': b'\x1b6',
                      'Up': b'\x1b[A', 'Down': b'\x1b[B', 'Right': b'\x1b[C',
                      'Left': b'\x1b[D', 'Prior': b'\x1b[5~', 'Next': b'\x1b[6~',
                      'Home': b'\x1b[H', 'End': b'\x1b[F', 'Delete': b'\x1b[3~'})
    if sym in shortcuts:
        return shortcuts[sym]
    special = {'Return': b'\r', 'KP_Enter': b'\r', 'Tab': b'\t',
               'BackSpace': b'\x7f', 'Escape': b'\x1b\x1b'}
    key = special.get(sym, char.encode('ascii', 'ignore'))
    if alt and len(key) == 1 and key.lower() in b'qfrz123456+-=jk\r\t':
        return b'\x1b' + key.lower()
    return key


def modified_key(sym, char, shift, x11_code=None):
    """Preserve modifier state on the UART. The guest assigns actions."""
    arrows = {'Up': 'A', 'Down': 'B', 'Right': 'C', 'Left': 'D'}
    digits = ('parenright', 'exclam', 'at', 'numbersign', 'dollar', 'percent',
              'asciicircum', 'ampersand', 'asterisk', 'parenleft')
    if sym in arrows:
        key = arrows[sym].encode()
    elif shift and x11_code is not None and 10 <= x11_code <= 19:
        # X11 evdev AE01..AE10. Shifted punctuation varies by layout
        # (e.g. ^ is Shift+3 on Turkish Q and Shift+6 on US keyboards).
        key = b'1234567890'[x11_code-10:x11_code-9]
    elif shift and sym in digits:
        key = str(digits.index(sym)).encode()
    elif sym in ('colon', 'semicolon'):
        key = b';'
    elif sym == 'space':
        key = b' '
    elif len(sym) == 1 and sym.isascii() and sym.isalnum():
        key = sym.lower().encode()
    else:
        key = keysym(sym, char, False)
        if len(key) != 1:
            return key
    return (b'\x1b^' if shift else b'\x1b!') + key


def button(x, y, scale, release, size=(WIDTH, HEIGHT)):
    x = max(0, min(size[0] - 1, x // scale))
    y = max(0, min(size[1] - 1, y // scale))
    return (b'\x1bR' if release else b'\x1bM') + f'{x:03}{y:03}'.encode()


class Display:
    def __init__(self, root, scale, send, size=(WIDTH, HEIGHT)):
        import tkinter as tk
        self.photo_image = tk.PhotoImage
        self.root, self.scale = root, scale
        self.size = size
        self.length = size[0] * size[1]
        self.pending = bytearray()
        self.previous = None
        self.image = tk.PhotoImage(master=root, width=size[0]*scale, height=size[1]*scale)
        self.screen = tk.Label(root, image=self.image, borderwidth=0, highlightthickness=0)
        self.screen.pack()
        root.title('K-THREE / framebuffer 0')
        root.resizable(False, False)
        root.withdraw()
        root.bind('<KeyPress>', lambda e: send(keysym(e.keysym, e.char, False)))
        x11 = root.tk.call('tk', 'windowingsystem') == 'x11'
        for modifier in ('Alt', 'Mod4'):
            root.bind(f'<{modifier}-KeyPress>', lambda e: send(modified_key(e.keysym, e.char, False)))
            root.bind(f'<{modifier}-Shift-KeyPress>', lambda e: send(
                modified_key(e.keysym, e.char, True, e.keycode if x11 else None)))
        self.screen.bind('<Button-1>', lambda e: send(button(e.x, e.y, scale, False, size)))
        self.screen.bind('<ButtonRelease-1>', lambda e: send(button(e.x, e.y, scale, True, size)))
        self.screen.bind('<Button-4>', lambda e: send(b'\x1b[5~'))
        self.screen.bind('<Button-5>', lambda e: send(b'\x1b[6~'))
        root.protocol('WM_DELETE_WINDOW', lambda: send(b'\x1bq'))

    def feed(self, data):
        self.pending.extend(data)
        while len(self.pending) >= self.length:
            frame = self.pending[:self.length]
            del self.pending[:self.length]
            width = self.size[0]
            top, bottom = changed_rows(self.previous, frame, width)
            if top == bottom:
                continue
            # Transport is still full-frame. Only upload the changed band
            # into the stable scaled image. Tk never interprets guest UI.
            data = ppm(frame[top*width:bottom*width], (width, bottom-top))
            patch = self.photo_image(master=self.root, data=data, format='PPM')
            self.root.tk.call(str(self.image), 'copy', str(patch),
                              '-to', 0, top*self.scale, '-zoom', self.scale, self.scale)
            self.previous = frame
            if frame.count(0) == self.length:
                self.root.withdraw()
            elif self.root.state() == 'withdrawn':
                self.root.deiconify()
                self.screen.focus_set()


def main():
    import tkinter as tk

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('image', type=Path)
    parser.add_argument('--net', action='store_true', help='attach KNet user-mode NAT and optional K3Crypto')
    parser.add_argument('--disk', type=Path, help='attach the persistent T27 guest disk')
    parser.add_argument('--wide', action='store_true', help='select the 486x324 scanout')
    parser.add_argument('--scale', type=int, choices=range(1, 7))
    args = parser.parse_args()
    if not os.isatty(0):
        parser.error('run from an interactive terminal')
    vm = Path(__file__).resolve().parents[1]/'build/k3vm'
    root = tk.Tk()
    root.withdraw()
    frames, sink = os.pipe()
    command = [str(vm), '--no-syscalls', '--control', '--memory-limit', '134217728',
               '--framebuffer-fd', str(sink), '-s', '0']
    size = WIDE if args.wide else (WIDTH, HEIGHT)
    if args.wide:
        command.append('--framebuffer-wide')
    if args.disk:
        command.extend(['--disk', str(args.disk)])
    network = nullcontext(([], ()))
    if args.net:
        from k3net import devices
        network = devices()
    saved = termios.tcgetattr(0)
    errors = []
    quitting = False

    def stop(*_):
        nonlocal quitting
        quitting = True
        root.quit()

    def tick():
        # Give Python signal handlers a chance to run on an idle display.
        if not quitting:
            root.after(200, tick)

    def failed(kind, value, tb):
        errors.append(value)
        stop()

    root.report_callback_exception = failed
    try:
        signal.signal(signal.SIGTERM, stop)
        signal.signal(signal.SIGHUP, stop)
        with network as (options, fds), subprocess.Popen(
                [*command, *options, str(args.image)], stdin=subprocess.PIPE,
                bufsize=0, pass_fds=(sink, *fds)) as guest:
            os.close(sink)
            sink = -1
            try:
                # A long paste can fill the UART pipe while the guest is
                # blocked presenting a frame. Keep the frame reader live.
                uart = guest.stdin.fileno()
                os.set_blocking(uart, False)
                pending = bytearray()

                def drain(fd, mask):
                    try:
                        n = os.write(fd, pending)
                    except BlockingIOError:
                        return
                    del pending[:n]
                    if not pending:
                        root.deletefilehandler(uart)
                        root.createfilehandler(0, tk.READABLE, receive_keys)

                def send(data):
                    if b'\x1d' in data:
                        stop()
                    elif data:
                        if not pending:
                            root.deletefilehandler(0)
                            root.createfilehandler(uart, tk.WRITABLE, drain)
                        pending.extend(data)

                scale = args.scale or default_scale(root.winfo_screenwidth(), root.winfo_screenheight(), size)
                display = Display(root, scale, send, size)

                def receive_frame(fd, mask):
                    data = os.read(fd, 65536)
                    if data:
                        display.feed(data)
                    else:
                        if display.pending:
                            raise IOError('incomplete K3 frame')
                        guest.wait(timeout=5)
                        stop()

                def receive_keys(fd, mask):
                    data = os.read(fd, 256)
                    if data:
                        send(data)
                    else:
                        stop()

                root.createfilehandler(frames, tk.READABLE, receive_frame)
                root.createfilehandler(0, tk.READABLE, receive_keys)
                mode = termios.tcgetattr(0)
                mode[0] &= ~(termios.ICRNL | termios.INLCR | termios.IGNCR | termios.IXON)
                mode[3] &= ~(termios.ECHO | termios.ICANON | termios.ISIG | termios.IEXTEN)
                mode[6][termios.VMIN], mode[6][termios.VTIME] = 1, 0
                termios.tcsetattr(0, termios.TCSANOW, mode)
                tick()
                root.mainloop()
                if errors:
                    raise errors[0]
                if guest.poll() is not None and guest.returncode:
                    raise RuntimeError(f'K3VM exited with status {guest.returncode}')
            finally:
                if guest.poll() is None:
                    guest.terminate()
    finally:
        termios.tcsetattr(0, termios.TCSANOW, saved)
        os.close(frames)
        if sink >= 0:
            os.close(sink)
        root.destroy()


if __name__ == '__main__':
    try:
        import tkinter as tk
    except ImportError:
        sys.exit('k3display: Python Tk is required for the graphical viewer')
    try:
        main()
    except (OSError, ValueError, tk.TclError, RuntimeError, subprocess.SubprocessError) as exc:
        sys.exit(f'k3display: {exc}')
