#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Linux terminal and pixel sink for K3VM. Guest code owns all rendering."""
import argparse
import os
from pathlib import Path
import signal
import subprocess
import sys
import termios

WIDTH, HEIGHT = 324, 216
FRAME = WIDTH * HEIGHT
LEVELS = (0, 128, 255)
PALETTE = [bytes((r, g, b)) for r in LEVELS for g in LEVELS for b in LEVELS]


def default_scale(width, height):
    # Leave space for the window frame and desktop panel.
    return max(1, min(3, (width - 16) // WIDTH, (height - 64) // HEIGHT))


def ppm(pixels):
    if len(pixels) != FRAME or max(pixels) >= len(PALETTE):
        raise ValueError('invalid K3 framebuffer')
    return b'P6\n324 216\n255\n' + b''.join(PALETTE[i] for i in pixels)


def keysym(sym, char, alt):
    shortcuts = {'F2': b'\x1b\r', 'F3': b'\x1b\t', 'F4': b'\x1bf',
                 'F5': b'\x1br', 'F6': b'\x1bq'}
    if sym in shortcuts:
        return shortcuts[sym]
    special = {'Return': b'\r', 'KP_Enter': b'\r', 'Tab': b'\t',
               'BackSpace': b'\x7f', 'Escape': b'\x1b'}
    key = special.get(sym, char.encode('ascii', 'ignore'))
    if alt and key.lower() in (b'q', b'f', b'r', b'\r', b'\t'):
        return b'\x1b' + key.lower()
    return key


def button(x, y, scale, release):
    x = max(0, min(WIDTH - 1, x // scale))
    y = max(0, min(HEIGHT - 1, y // scale))
    return (b'\x1bR' if release else b'\x1bM') + f'{x:03}{y:03}'.encode()


class Display:
    def __init__(self, root, scale, send):
        import tkinter as tk
        self.photo_image = tk.PhotoImage
        self.root, self.scale = root, scale
        self.pending = bytearray()
        self.screen = tk.Label(root, borderwidth=0, highlightthickness=0)
        self.screen.pack()
        root.title('K-THREE / framebuffer 0')
        root.resizable(False, False)
        root.withdraw()
        root.bind('<KeyPress>', lambda e: send(keysym(e.keysym, e.char, False)))
        root.bind('<Alt-KeyPress>', lambda e: send(keysym(e.keysym, e.char, True)))
        self.screen.bind('<Button-1>', lambda e: send(button(e.x, e.y, scale, False)))
        self.screen.bind('<ButtonRelease-1>', lambda e: send(button(e.x, e.y, scale, True)))
        root.protocol('WM_DELETE_WINDOW', lambda: send(b'\x1bq'))

    def feed(self, data):
        self.pending.extend(data)
        while len(self.pending) >= FRAME:
            frame = self.pending[:FRAME]
            del self.pending[:FRAME]
            self.image = self.photo_image(master=self.root, data=ppm(frame), format='PPM').zoom(self.scale)
            self.screen.configure(image=self.image)
            if not any(frame):
                self.root.withdraw()
            elif self.root.state() == 'withdrawn':
                self.root.deiconify()
                self.screen.focus_set()


def main():
    import tkinter as tk

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('image', type=Path)
    parser.add_argument('--disk', type=Path, help='attach the persistent T27 guest disk')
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
    if args.disk:
        command.extend(['--disk', str(args.disk)])
    command.append(str(args.image))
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
        with subprocess.Popen(command, stdin=subprocess.PIPE, bufsize=0, pass_fds=(sink,)) as guest:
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

                scale = args.scale or default_scale(root.winfo_screenwidth(), root.winfo_screenheight())
                display = Display(root, scale, send)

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
