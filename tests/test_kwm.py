#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Drive KWM on a Kbuild image and validate real guest pixels and task transitions."""
import argparse
import fcntl
import hashlib
import json
import os
from pathlib import Path
import pty
import re
import secrets
import select
import subprocess
import termios
import time
from test_trinitas_boot import ROOT, PROMPT, check_vmlinux, require, watch_points

WIDTH, HEIGHT = 324, 216
PIXELS = WIDTH * HEIGHT


def check_echo(image, token):
    # Decode only the last output row, not the echoed command line.
    source = (ROOT/'linux/user/kwm_font.h').read_text()
    glyphs = re.findall(r'^    G\(([01,]+)\)', source, re.M)
    require(len(glyphs) == 95, 'incomplete printable character set')
    for pos, char in enumerate(token):
        columns = glyphs[ord(char) - 32].split(',')
        for x, column in enumerate(columns + ['0']):
            for y, digit in enumerate(column.zfill(7)):
                expected = 26 if digit == '1' else 0
                pixel = image[(168 + y)*WIDTH + 14 + pos*6 + x]
                require(pixel == expected, 'kbox echo output mismatch')


def exercise(vm, master, frames, dest):
    deadline = time.monotonic() + 600
    uart = bytearray()
    buf = bytearray()
    shots = {}

    def receive():
        left = deadline - time.monotonic()
        ready = select.select([vm.stdout, frames], [], [], max(0, left))[0]
        if not ready or left <= 0:
            raise TimeoutError('guest did not respond within 600 seconds')
        for stream in ready:
            data = os.read(frames if stream == frames else stream.fileno(), 65536)
            require(data, 'VM stream closed prematurely')
            if stream == frames:
                buf.extend(data)
            else:
                uart.extend(data)
                (dest/'guest.stdout').write_bytes(uart)
                for error in (b'Kernel panic', b'WARNING: CPU:', b'BUG:', b'K3 user fault'):
                    require(error not in uart, 'guest reported ' + error.decode())

    def send(data):
        require(os.write(master, data) == len(data), 'short key write')

    def frame(name=None):
        while len(buf) < PIXELS:
            receive()
            require(not uart.endswith(PROMPT), 'kwm exited before present')
        image = bytes(buf[:PIXELS])
        del buf[:PIXELS]
        require(max(image) < 27, 'bad RGB index')
        if name:
            (dest/(name + '.rgb3')).write_bytes(image)
            shots[name] = hashlib.sha256(image).hexdigest()
        return image

    while not uart.endswith(PROMPT):
        receive()
    require(uart.startswith(b'Linux version 6.18.67 ') and
            b'Trinitas kinit (PID 1)\n' in uart, 'wrong kernel or init')
    send(b'kwm --check\r')
    receive()
    while not uart.endswith(PROMPT):
        receive()
    require(b'pixel readback and bounds verified' in uart, 'device check failed')
    send(b'kwm\r')
    receive()
    first = frame('desktop')
    require(set(first) == set(range(27)) and first[24 * WIDTH + 7] == 8,
            'missing palette or focused window')
    token = secrets.token_hex(3)
    line = b'echo ' + token.encode()
    send(line + b'\r')
    for _ in line:
        frame()
    output = frame('command')
    require(output != first, 'command produced no visible changes')
    check_echo(output, token)
    send(b'\x1b\r')
    tiled = frame('tiles')
    require(tiled[24 * WIDTH + 165] == 8 and tiled[24 * WIDTH + 7] == 13,
            'new window not active')
    send(b'\x1b\t')
    focused = frame('focused')
    require(focused[24 * WIDTH + 165] == 13 and focused[24 * WIDTH + 7] == 8,
            'focus did not change')
    send(b'\x1bf')
    floating = frame('float')
    require(floating[29 * WIDTH + 13] == 8, 'layout switch failed')
    send(b'\x1bM023036\x1bR055060')
    frame()
    moved = frame('drag')
    require(moved[53 * WIDTH + 45] == 8 and moved[29 * WIDTH + 13] == 4,
            'title drag did not move window')
    send(b'\x1bq')
    frame()
    send(b'\x1bq')
    require(not any(frame('closed')), 'closing left stale pixels')
    while not uart.endswith(PROMPT):
        receive()
    send(b'echo $?\r')
    receive()
    while not uart.endswith(PROMPT):
        receive()
    require(uart.endswith(b'echo $?\n0\nksh$ '), 'nonzero exit or PID 1 lost terminal')
    send(b'\x1d')
    require(vm.wait(timeout=10) == 130, 'unexpected VM exit')
    return dict(frames=shots, token=token)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    out, dest = args.out.resolve(), args.output.resolve()
    dest.mkdir(parents=True)
    args.vmlinux = out/'vmlinux'
    args.image = out/'vmlinux.k3b'
    args.map = out/'vmlinux.map.json'
    kernel, init, kwm = [json.loads((out/(n+'.map.json')).read_bytes())
                         for n in ('vmlinux', 'init', 'kwm')]
    check_vmlinux(args, watch_points(kernel, init))
    names = ['start', 'fn_start_kernel', 'fn_k3fb_init', 'fn_k3fb_read', 'fn_k3fb_write',
             'fn_k3fb_ioctl', 'fn_k3fb_rects', 'fn_sys_execve', 'fn_release_task']
    pcs = {}
    for line in (out/'System.map').read_text().splitlines():
        addr, kind, name = line.split()
        if name in names:
            require(kind.lower() == 't' and name not in pcs, 'ambiguous symbol')
            pcs[name] = int(addr, 16)
    require(len(pcs) == len(names), 'missing kernel symbols')
    pcs['fn_kwm_run'] = kwm['exports']['fn_kwm_run']

    def hashes():
        return {name: hashlib.sha256((out/name).read_bytes()).hexdigest()
                for name in ('vmlinux', 'System.map', 'vmlinux.k3b', 'vmlinux.map.json',
                             'init.map.json', 'kwm.map.json', 'kbox.map.json')}

    original = hashes()
    trace = dest/'instructions.log'
    master, slave = pty.openpty()
    frames, sink = os.pipe()
    saved = termios.tcgetattr(slave)
    command = [str(ROOT/'build/k3vm'), '--control', '--uart-terminal', '--memory-limit',
               '134217728', '-s', '4000000000', '--framebuffer-fd', str(sink)]
    for pc in pcs.values():
        command.extend(['--trace-pc', str(pc)])
    command.append(str(args.image))
    (dest/'command.json').write_text(json.dumps(command, indent=2)+'\n')
    try:
        with trace.open('wb') as err:
            with subprocess.Popen(command, stdin=slave, stdout=subprocess.PIPE, stderr=err,
                                  start_new_session=True, pass_fds=(sink,),
                                  preexec_fn=lambda: fcntl.ioctl(0, termios.TIOCSCTTY, 0)) as vm:
                try:
                    result = exercise(vm, master, frames, dest)
                finally:
                    if vm.poll() is None:
                        vm.kill()
        require(termios.tcgetattr(slave) == saved, 'terminal not restored')
    finally:
        for fd in (master, slave, frames, sink):
            os.close(fd)
    visits = {}
    for name, pc in pcs.items():
        mode = 'user' if name == 'fn_kwm_run' else 'kernel'
        pattern = rf' pc={pc} .*after_asid=(\d+) after_mode={mode}'
        hits = re.findall(pattern, trace.read_text())
        require(hits and all((int(i) > 0) == (mode == 'user') for i in hits), name)
        visits[name] = len(hits)
    require(visits['fn_sys_execve'] >= 3 and visits['fn_release_task'] >= 3,
            'missing KWM or kbox child lifecycle')
    require(hashes() == original, 'inputs changed during execution')
    result.update(sha256=original, trace_pcs=pcs, visits=visits)
    (dest/'execution.json').write_text(json.dumps(result, indent=2)+'\n')
    print('PASS: T27 framebuffer, child command, tiling, focus, drag and shell return')


if __name__ == '__main__':
    main()
