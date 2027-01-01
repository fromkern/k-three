#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Drive KWM on a Kbuild image and validate real guest pixels and task transitions."""
import argparse
from contextlib import nullcontext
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


def check_output(image, token, left=14):
    # Decode only the last output row, not the echoed command line.
    source = (ROOT/'linux/user/kwm_font.h').read_text()
    glyphs = re.findall(r'^    G\(([01,]+)\)', source, re.M)
    require(len(glyphs) == 95, 'incomplete printable character set')
    for pos, char in enumerate(token):
        columns = glyphs[ord(char) - 32].split(',')
        for x, column in enumerate(columns + ['0']):
            for y, digit in enumerate(column.zfill(7)):
                expected = 26 if digit == '1' else 0
                pixel = image[(168 + y)*WIDTH + left + pos*6 + x]
                require(pixel == expected, f'terminal output mismatch for {token!r} at {pos}')


def exercise(vm, master, frames, dest, wide=False, files=False, browser=False, live=False,
             i3=False, tde=False):
    pixels = 486*324 if wide else PIXELS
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
        while len(buf) < pixels:
            receive()
            require(len(buf) >= pixels or not uart.endswith(PROMPT), 'kwm exited before present')
        image = bytes(buf[:pixels])
        del buf[:pixels]
        require(max(image) < 27, 'bad RGB index')
        if name:
            (dest/(name + '.rgb3')).write_bytes(image)
            shots[name] = hashlib.sha256(image).hexdigest()
        return image

    def run(line, name):
        send(line + b'\r')
        for _ in line:
            frame()
        return frame(name)

    while not uart.endswith(PROMPT):
        receive()
    require(uart.startswith(b'Linux version 6.18.67 ') and
            b'Trinitas kinit (PID 1)\n' in uart, 'wrong kernel or init')
    send(b'kwm --check\r')
    receive()
    while not uart.endswith(PROMPT):
        receive()
    require(b'pixel readback and bounds verified' in uart, 'device check failed')
    send(b'tde\r' if tde else b'i3\r' if i3 else b'kweb example.com\r' if live
         else b'kweb\r' if browser else b'kwm\r')
    receive()
    first = frame('desktop')
    if tde:
        from kwm_showcase import desktop
        return desktop(vm, first, send, frame, run, receive, uart, shots)
    if i3:
        from kwm_showcase import tiling
        return tiling(vm, first, send, frame, run, receive, uart, shots)
    if browser:
        from kwm_showcase import web
        return web(vm, first, send, frame, run, receive, uart, shots, live)
    if files:
        from kwm_showcase import file_ops
        return file_ops(vm, send, frame, run, receive, uart, shots)
    if wide:
        from kwm_showcase import showcase
        return showcase(vm, first, send, frame, run, receive, uart, shots)
    require(set(first) == set(range(27)) and first[24 * WIDTH + 7] == 8,
            'missing palette or focused window')
    token = secrets.token_hex(3)
    output = run(b'echo ' + token.encode(), 'command')
    require(output != first, 'command produced no visible changes')
    check_output(output, token)
    check_output(run(b'uname -sr', 'kernel'), 'Linux 6.18.67')
    send(b'\x1b\r')
    tiled = frame('tiles')
    require(tiled[24 * WIDTH + 165] == 8 and tiled[24 * WIDTH + 7] == 13,
            'new window not active')
    run(b'cd /etc', None)
    check_output(run(b'pwd', 'directory'), '/etc', left=172)
    send(b'\x1b\t')
    focused = frame('focused')
    require(focused[24 * WIDTH + 165] == 13 and focused[24 * WIDTH + 7] == 8,
            'focus did not change')
    check_output(run(b'pwd', 'paths'), '/ ')
    send(b'\x1bf')
    floating = frame('float')
    require(floating[29 * WIDTH + 13] == 8, 'layout switch failed')
    send(b'\x1bM023032\x1bR055056')
    frame()
    moved = frame('drag')
    require(moved[53 * WIDTH + 45] == 8 and moved[29 * WIDTH + 13] == 4,
            'title drag did not move window')
    send(b'\x1bq')
    frame()
    # A cancelled click must leave the window up. The final release
    # must reach KWM before the parent gets the console back.
    send(b'\x1bM296062\x1bR224102')
    frame()
    require(frame()[57 * WIDTH + 91] == 8, 'release outside close button closed the window')
    send(b'\x1bM296062\x1bR296062')
    frame()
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


def verify_trace(trace, pcs):
    """User PCs can also be fetched in the PID 1 or kbox address space."""
    hits = {}
    for name, pc in pcs.items():
        mode = 'user' if name in ('fn_kwm_run', 'fn_web_parse', 'fn_wm_layout', 'fn_tde_panel') else 'kernel'
        pattern = rf'^fetched=(\d+) pc={pc} .*after_asid=(\d+) after_mode={mode}'
        events = [(int(step), int(asid)) for step, asid in re.findall(pattern, trace, re.M)]
        require(events and all((asid > 0) == (mode == 'user') for _, asid in events), name)
        hits[name] = events
    execs = hits['fn_sys_execve']
    require(len(execs) >= 4 and len(hits['fn_release_task']) >= 4,
            'missing KWM or kbox child lifecycle')
    # The first exec is --check. After the second exec KWM queries the
    # geometry, enters kwm_run and submits its first rectangle batch.
    start, end = execs[1][0], execs[2][0]
    queries = [step for step, _ in hits['fn_k3fb_ioctl'] if start < step < end]
    draws = [step for step, _ in hits['fn_k3fb_rects'] if start < step < end]
    require(len(queries) >= 2 and draws and queries[1] < draws[0],
            'missing desktop probe or first draw')
    entry = [(step, asid) for step, asid in hits['fn_kwm_run'] if queries[0] < step < queries[1]]
    require(len(entry) == 1, 'missing or ambiguous KWM user entry')
    hits['fn_kwm_run'] = entry
    if 'fn_wm_layout' in hits:
        hits['fn_wm_layout'] = [(step, a) for step, a in hits['fn_wm_layout'] if a == entry[0][1]]
        require(len(hits['fn_wm_layout']) >= 20, 'missing native layout execution')
    if 'fn_tde_panel' in hits:
        hits['fn_tde_panel'] = [(step, a) for step, a in hits['fn_tde_panel'] if a == entry[0][1]]
        require(len(hits['fn_tde_panel']) >= 20, 'missing guest desktop panel')
    if 'fn_web_parse' in hits:
        hits['fn_web_parse'] = [(step, a) for step, a in hits['fn_web_parse'] if a == entry[0][1]]
        require(len(hits['fn_web_parse']) >= 5, 'missing KWeb parser visits in desktop ASID')
    return dict(visits={name: len(events) for name, events in hits.items()},
                kwm_first_fetch=entry[0][0], kwm_asid=entry[0][1])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--wide', action='store_true', help='run the 486x324 application and layout suite')
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--i3', action='store_true', help='exercise native i3 tiling and workspaces')
    mode.add_argument('--tde', action='store_true', help='exercise Tria Desktop in the wide guest')
    mode.add_argument('--web', action='store_true', help='check offline KWeb in the wide desktop')
    mode.add_argument('--web-live', action='store_true', help='also load example.com over guest HTTPS')
    mode.add_argument('--file-ops', action='store_true', help='exercise native filesystem commands in a wide RAM session')
    args = parser.parse_args()
    browser = args.web or args.web_live
    if args.file_ops or browser or args.i3 or args.tde:
        args.wide = True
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
    if args.i3 or args.tde:
        names.append('fn_k3fb_stamps')
    elif args.wide:
        names.extend(['fn_k3fb_stamps', 'fn_sys_getdents', 'fn_sys_statx'])
        if args.file_ops:
            names.extend(['fn_sys_mkdir', 'fn_sys_rename', 'fn_sys_unlink', 'fn_sys_utimensat'])
        elif not browser:
            names.append('fn_k3_sys_activity')
        if args.web_live:
            names.extend(['fn_knet_tcp_connect', 'fn_knet_tcp_read', 'fn_knet_crypto_call'])
    pcs = {}
    for line in (out/'System.map').read_text().splitlines():
        addr, kind, name = line.split()
        if name in names:
            require(kind.lower() == 't' and name not in pcs, 'ambiguous symbol')
            pcs[name] = int(addr, 16)
    require(len(pcs) == len(names), 'missing kernel symbols')
    pcs['fn_kwm_run'] = kwm['exports']['fn_kwm_run']

    if args.i3 or args.tde:
        pcs['fn_wm_layout'] = kwm['exports']['fn_wm_layout']
    if args.tde:
        pcs['fn_tde_panel'] = kwm['exports']['fn_tde_panel']
    network = nullcontext(([], ()))
    if browser:
        pcs['fn_web_parse'] = kwm['exports']['fn_web_parse']
    if args.web_live:
        from test_knet_http import tcp_streams, tls_records
        from k3net import devices
        network = devices(dest/'wire.pcap')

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
    if args.wide:
        command.append('--framebuffer-wide')
    for pc in pcs.values():
        command.extend(['--trace-pc', str(pc)])
    try:
        with trace.open('wb') as err, network as (options, extra_fds):
            command.extend([*options, str(args.image)])
            (dest/'command.json').write_text(json.dumps(command, indent=2)+'\n')
            with subprocess.Popen(command, stdin=slave, stdout=subprocess.PIPE, stderr=err,
                                  start_new_session=True, pass_fds=(sink, *extra_fds),
                                  preexec_fn=lambda: fcntl.ioctl(0, termios.TIOCSCTTY, 0)) as vm:
                try:
                    result = exercise(vm, master, frames, dest, args.wide, args.file_ops,
                                      browser, args.web_live, args.i3, args.tde)
                finally:
                    if vm.poll() is None:
                        vm.kill()
        require(termios.tcgetattr(slave) == saved, 'terminal not restored')
    finally:
        for fd in (master, slave, frames, sink):
            os.close(fd)
    result.update(verify_trace(trace.read_text(), pcs))
    require(hashes() == original, 'inputs changed during execution')
    if args.web_live:
        sent, received, packets = tcp_streams(dest/'wire.pcap', 443)
        require(b'example.com' in sent[:5 + int.from_bytes(sent[3:5], 'big')] and
                tls_records(sent).count(23) >= 2 and tls_records(received).count(23) >= 2 and
                b'GET / HTTP/' not in sent, 'missing encrypted example.com exchange')
        result.update(tcp_packets=packets)
    result.update(sha256=original, trace_pcs=pcs)
    (dest/'execution.json').write_text(json.dumps(result, indent=2)+'\n')
    if args.tde:
        print('PASS: Tria Desktop shell, task buttons, settings and window state')
        return
    if args.i3:
        print('PASS: native i3 layout, application menu, workspaces and input')
        return
    if browser:
        print('PASS: KWeb guest HTML and navigation' + (' with live HTTPS' if args.web_live else ''))
        return
    if args.wide:
        print('PASS: KWM applications on the wide guest framebuffer')
        return
    print('PASS: T27 framebuffer, child command, tiling, focus, drag and shell return')


if __name__ == '__main__':
    main()
