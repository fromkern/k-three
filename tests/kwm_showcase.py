# SPDX-License-Identifier: EUPL-1.2
"""Check guest pixels in the 486x324 profile, after real UART events."""
import re
import secrets
import time
from test_trinitas_boot import ROOT, PROMPT, require

WIDTH = 486
FONT = re.findall(r'^    G\(([01,]+)\)', (ROOT/'linux/user/kwm_font.h').read_text(), re.M)


def match(image, x, y, token, ink, scale=1):
    for i, c in enumerate(token):
        cols = FONT[ord(c) - 32].split(',')
        for dx, col in enumerate(cols):
            for dy, bit in enumerate(col.zfill(7)):
                for sy in range(scale):
                    pos = (y + dy*scale + sy)*WIDTH + x + (i*6 + dx)*scale
                    if any((p == ink) != (bit == '1') for p in image[pos:pos+scale]):
                        return False
    return True


def integer(image, x, y, ink, width):
    digits = ''
    for i in range(width):
        digit = next((c for c in '0123456789' if match(image, x + 6*i, y, c, ink)), '')
        if not digit:
            break
        digits += digit
    return int(digits) if digits else -1


def showcase(vm, first, send, frame, run, receive, uart, shots):
    start = time.monotonic()
    checks = []
    times = {}

    def check(ok, msg):
        if not ok:
            print('FAILED', msg, flush=True)
            checks.append(msg)

    def step(keys, shot=None):
        if keys:
            send(keys)
        data = frame(shot)
        if shot:
            times[shot] = round(time.monotonic() - start, 2)
        return data

    def click(x, y, name):
        step(f'\x1bM{x:03}{y:03}'.encode())
        return step(f'\x1bR{x:03}{y:03}'.encode(), name)

    check(set(first) == set(range(27)), 'wide palette')
    fetch = run(b'kfetch', 'kfetch')
    times['kfetch'] = round(time.monotonic() - start, 2)
    check(any(match(fetch, 14, y, 'Kernel', 24) and match(fetch, 74, y, 'Linux 6.18.67', 26)
              for y in range(276, 44, -9)), 'kfetch kernel')
    edit = step(b'\x1b[A', 'history')
    check(match(edit, 26, 287, 'kfetch', 26), 'command history')
    step(b'\x15')
    about = step(b'\x1b5', 'about')
    check(match(about, 56, 108, '6.18.67', 26), 'uname release')
    check(match(about, 14, 141, '729', 26), 'page size')
    click(188, 8, 'calculator')
    for c in b'b1T+11':
        step(bytes([c]))
    result = click(238, 250, 'sum')
    check(match(result, 14, 57, '6', 26, 2) and match(result, 14, 78, '1T0', 24),
          'balanced arithmetic')
    step(b'\x1b1')
    run(b'cd /etc', 'changed')
    files = step(b'\x1b3', 'files')
    check(match(files, 29, 43, '/etc', 8), 'browser current directory')
    for i in range(12):
        top = 58 + 13*i
        if any(match(files, 29, top, 'os-release', color) for color in (26, 17)):
            preview = click(44, top, 'preview')
            check(match(preview, 14, 59, 'NAME="Trinitas"', 26), 'file preview')
            step(b'\x1b[D', 'back')
            break
    else:
        check(False, 'os-release in directory')
    root = step(b'\x1b[D', 'parent')
    check(match(root, 29, 43, '/ ', 8), 'folder parent')
    step(b'\x1b\r', 'tiles')
    stats = step(b'\x1b2', 'stats')
    check(match(stats, 253, 83, 'PID', 26), 'process table')
    check(any(match(stats, 313, 96+10*i, 'kwm', 8) for i in range(12)), 'current process')
    check(0 <= integer(stats, 446, 45, 26, 3) <= 100, 'CPU percent')
    check(0 < integer(stats, 446, 57, 26, 3) <= 100, 'RAM percent')
    check(integer(stats, 307, 271, 26, 10) > 0, 'used cells')
    check(match(stats, 253, 289, 'Live', 13), 'monitor polling')
    sample = step(b'', 'sample')
    before = [integer(stats, 307, y, 26, 10) for y in (236, 247, 258)]
    after = [integer(sample, 307, y, 26, 10) for y in (236, 247, 258)]
    check(min(before+after) >= 0 and sum(after) > sum(before), 'accounting did not advance')
    print('demo times', times, 'guest CPU ms', before, after, flush=True)
    step(b'\x1b1')
    step(b'\x1bM242076')
    resized = step(b'\x1bR222076', 'divider')
    check(resized[24*WIDTH+226] == 8 and resized[24*WIDTH+223] == 4, 'drag split')
    step(b'\x1bq')
    step(b'\x1b1')
    listing = run(b'ls -l', 'listing')
    check(any(match(listing, 14, y, 'os-release', 26) for y in range(276, 44, -9)),
          'native ls -l')
    run(b'kfetch --full', 'details')
    scroll = step(b'\x1b[5~', 'scroll')
    check(match(scroll, 14, 287, 'SCROLL', 24), 'terminal scrollback')
    step(b'\x1b[F')
    token = secrets.token_hex(3)
    wrap = run(b'echo ' + b'a'*54 + token.encode(), 'wrap')
    check(match(wrap, 14, 267, 'a'*54, 26) and match(wrap, 14, 276, token, 26),
          'dynamic echo wrapping')
    step(b'\x1bf', 'float')
    step(b'\x1bM332268')
    floating = step(b'\x1bR383285', 'resized')
    check(floating[289*WIDTH+387] == 8, 'resize handle')
    zoom = step(b'\x1bz', 'zoom')
    check(zoom[24*WIDTH+477] == 8 and zoom[24*WIDTH+7] == 8, 'zoom')
    check(not any(step(b'\x1bq', 'closed')), 'residual frame')
    while not uart.endswith(PROMPT):
        receive()
    send(b'echo $?\r')
    receive()
    while not uart.endswith(PROMPT):
        receive()
    check(uart.endswith(b'echo $?\n0\nksh$ '), 'console status')
    send(b'\x1d')
    require(vm.wait(timeout=10) == 130, 'VM exit')
    require(not checks, ', '.join(checks))
    return dict(frames=shots, seconds=times, activity_ms=[before, after], token=token)


def file_ops(vm, send, frame, run, receive, uart, shots):
    """Use a fresh RAM root and exercise the native kbox applets via KWM."""
    token = secrets.token_hex(3)
    directory = '/tmp/k' + token

    def key(data, name=None):
        send(data)
        return frame(name)

    def locate(image, name):
        for i in range(12):
            if any(match(image, 29, 58 + 13*i, name, color) for color in (26, 17, 24)):
                return i
        return -1

    run(('mkdir ' + directory).encode(), 'mkdir')
    run(('cd ' + directory).encode(), 'cd')
    run(b'touch blank', 'touch')
    run(b'cp /etc/os-release copy', 'copy')
    listing = key(b'\x1b3', 'created')
    require(match(listing, 29, 43, directory, 8) and locate(listing, 'blank') >= 0 and
            locate(listing, 'copy') >= 0, 'created files missing')
    key(b'\x1b1')
    run(b'mv copy moved', 'move')
    run(b'rm blank', 'remove')
    listing = key(b'\x1b3', 'remaining')
    require(locate(listing, 'moved') == 0 and locate(listing, 'blank') < 0 and
            locate(listing, 'copy') < 0, 'rename or unlink failed')
    preview = key(b'\r', 'contents')
    require(match(preview, 14, 59, 'NAME="Trinitas"', 26), 'copy contents changed')
    require(not any(key(b'\x1bq', 'closed')), 'residual frame')
    while not uart.endswith(PROMPT):
        receive()
    send(b'echo $?\r')
    receive()
    while not uart.endswith(PROMPT):
        receive()
    require(uart.endswith(b'echo $?\n0\nksh$ '), 'file browser exit status')
    send(b'\x1d')
    require(vm.wait(timeout=10) == 130, 'unexpected VM exit')
    return dict(frames=shots, token=token)
