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


def web(vm, first, send, frame, run, receive, uart, shots, live):
    """Validate guest-drawn text, links and address input in the T27X process."""
    def step(keys, name=None):
        send(keys)
        return frame(name)

    if live:
        require(match(first, 16, 62, 'Loading...', 24), 'missing guest request')
        page = frame('example')
        require(match(page, 29, 44, 'https://example.com/', 17), 'HTTPS address')
        require(match(page, 67, 28, 'Example Domain', 0) and
                match(page, 16, 60, 'Example Domain', 24, 2) and
                match(page, 16, 85, 'This domain is for use', 26),
                'missing guest HTML title or text')
        first = step(b'h', 'start')
    require(match(first, 16, 59, 'KWeb', 24) and
            match(first, 16, 69, 'Static HTML on K-THREE.', 26), 'missing home page')
    require(match(step(b'\t'), 40, 109, 'example.com', 24), 'link focus')
    step(b'\t')
    guide = step(b'\r', 'keys')
    require(match(guide, 16, 59, 'Keyboard & mouse', 24), 'relative link or entity decoding')
    require(match(step(b'\x1b[D'), 16, 59, 'KWeb', 24), 'back navigation')
    step(b'\x1bM025140')
    require(match(step(b'\x1bR025140'), 16, 59, 'Keyboard & mouse', 24), 'click link')
    step(b'l')
    for c in b'/dev/console':
        step(bytes([c]))
    failed = step(b'\r', 'denied')
    require(match(failed, 15, 289, 'Cannot open file', 22) and
            match(failed, 16, 59, 'Keyboard & mouse', 24), 'device or failed navigation')
    step(b'\x1b1')
    run(b'cd /web', None)
    run(b'echo ready', None)
    run(b'uname -sr', None)
    listing = step(b'\x1b3')
    row = next((i for i in range(2) if match(listing, 29, 58+13*i, 'index.html', 26)
                or match(listing, 29, 58+13*i, 'index.html', 17)), None)
    require(row is not None, 'missing guest file')
    if row:
        step(b'\x1b[B')
    require(match(step(b'\r', 'from-files'), 16, 59, 'KWeb', 24), 'open HTML from Files')
    step(b'\x1b1')
    require(match(run(b'kweb keys.html', 'relative'), 16, 59, 'Keyboard & mouse', 24),
            'terminal relative path')
    require(not any(step(b'\x1bq', 'closed')), 'residual frame')
    while not uart.endswith(PROMPT):
        receive()
    send(b'echo $?\r')
    receive()
    while not uart.endswith(PROMPT):
        receive()
    require(uart.endswith(b'echo $?\n0\nksh$ '), 'KWeb exit status')
    send(b'\x1d')
    require(vm.wait(timeout=10) == 130, 'VM exit')
    return dict(frames=shots)


def tiling(vm, first, send, frame, run, receive, uart, shots):
    """Drive the i3 profile over the real UART and inspect the guest scanout."""
    def step(keys, name=None):
        send(keys)
        return frame(name)

    def alt(key, name=None, shift=False):
        return step((b'\x1b^' if shift else b'\x1b!') + key, name)

    def click(x, y, name):
        step(f'\x1bM{x:03}{y:03}'.encode())
        return step(f'\x1bR{x:03}{y:03}'.encode(), name)

    require(match(first, 6, 4, 'Term', 26) and match(first, 7, 20, '$', 8),
            'first terminal')
    token = secrets.token_hex(3)
    require(match(run(b'echo ' + token.encode(), 'echo'), 7, 29, token, 26),
            'native command output')
    require(match(run(b'uname -sr', 'kernel'), 7, 47, 'Linux 6.18.67', 26),
            'guest kernel identity')
    run(b'clear', None)
    require(match(run(b'kfetch', 'report'), 67, 38, 'Linux 6.18.67', 26), 'kfetch')
    split = alt(b'\r', 'split')
    require(match(split, 6, 4, 'Term', 13) and match(split, 250, 4, 'Term', 26),
            'two horizontal terminals')
    require(match(step(b'\x1b6'), 253, 35, 'KWeb', 24), 'second pane')
    alt(b'v')
    require(match(alt(b'd', 'menu'), 261, 4, 'Term', 26), 'application menu')
    require(match(run(b'calc', 'nested'), 250, 159, 'Calc', 26), 'vertical split')
    for key in b'27+3':
        step(bytes([key]))
    three = step(b'=', 'three')
    require(match(three, 269, 186, '30', 26) and match(three, 269, 197, '1010', 24)
            and match(three, 253, 35, 'KWeb', 24), 'three native views')
    alt(b'r')
    changed = step(b'\x1b[A', 'resize')
    require(match(changed, 197, 313, 'resize', 24) and match(changed, 250, 168, 'Calc', 26),
            'resize mode')
    step(b'\r')
    require(match(alt(b'A'), 250, 4, 'KWeb', 26), 'directional focus')
    require(match(alt(b'w', 'tabs'), 248, 3, 'KWeb', 26), 'tabbed group')
    require(match(click(410, 6, 'tab-click'), 250, 17, 'Calc', 26), 'tab click')
    require(match(alt(b's', 'stack'), 250, 30, 'Calc', 26), 'stacked group')
    alt(b'2', 'sent', True)
    moved = click(26, 316, 'workspace')
    require(match(moved, 6, 4, 'Calc', 26) and match(moved, 7, 33, '30', 26, 2),
            'workspace transfer lost state')
    require(match(alt(b' ', 'floating', True), 87, 36, 'Calc', 26), 'floating')
    step(b'\x1bM099038')
    require(match(step(b'\x1bR112052', 'drag'), 100, 50, 'Calc', 26), 'title drag')
    full = alt(b'f', 'fullscreen')
    require(match(full, 6, 18, '30', 26, 2), 'fullscreen content')
    alt(b'f')
    alt(b'1')
    alt(b'D', 'reordered', True)
    step(b'\x1bM242110')
    divider = step(b'\x1bR262110', 'divider')
    require(match(divider, 270, 4, 'Term', 13), 'move and divider drag')
    require(match(alt(b'3', 'empty'), 165, 148, 'Alt+Enter', 26), 'empty workspace')
    alt(b'\r')
    alt(b'q', 'close', True)
    # Workspace 1 already owns one page. Occupy the rest of the page
    # and directory pools across workspaces, including inactive views.
    for number in (b'3', b'4', b'5'):
        alt(number)
        require(match(step(b'\x1b3'), 6, 4, 'Files', 26), 'new Files window')
        if number != b'5':
            require(match(step(b'\x1b6'), 6, 4, 'KWeb', 26), 'new KWeb view')
    alt(b'6')
    for shortcut, label in [(b'\x1b6', 'KWeb'), (b'\x1b3', 'Files')]:
        limited = step(shortcut, label.lower() + '-limit')
        require(match(limited, 197, 313, label + ' limit reached', 22) and
                match(limited, 165, 148, 'Alt+Enter', 26), 'capacity changed workspace')
    require(match(alt(b'3'), 6, 4, 'KWeb', 26), 'lost previous owner')
    alt(b'q', shift=True)
    alt(b'6')
    require(match(step(b'\x1b6'), 6, 4, 'KWeb', 26), 'page slot not released')
    require(match(step(b'\x1b3'), 6, 4, 'Files', 26), 'directory slot not released')
    quit_bar = alt(b'e', 'quit', True)
    require(match(quit_bar, 6, 5, 'Exit KWM?', 26), 'exit confirmation')
    require(not any(step(b'\r', 'closed')), 'residual frame')
    while not uart.endswith(PROMPT):
        receive()
    send(b'echo $?\r')
    receive()
    while not uart.endswith(PROMPT):
        receive()
    require(uart.endswith(b'echo $?\n0\nksh$ '), 'i3 exit status')
    send(b'\x1d')
    require(vm.wait(timeout=10) == 130, 'VM exit')
    return dict(frames=shots, token=token)


def desktop(vm, first, send, frame, run, receive, uart, shots):
    """Inspect guest-owned desktop state via the Linux framebuffer and UART."""
    def step(keys, name=None):
        send(keys)
        return frame(name)

    def click(x, y, name=None):
        step(f'\x1bM{x:03}{y:03}'.encode())
        return step(f'\x1bR{x:03}{y:03}'.encode(), name)

    require(match(first, 9, 32, 'Terminal', 26) and match(first, 23, 313, 'TDE', 0)
            and first[129*WIDTH+306] == 24, 'desktop or sunset missing')
    # Press and release in different icons must not activate either.
    step(b'\x1bM032020')
    cancel = step(b'\x1bR032070')
    require(cancel[:308*WIDTH] == first[:308*WIDTH], 'cancelled icon press')
    window = click(32, 18, 'terminal')
    require(match(window, 73, 24, 'Term', 0), 'desktop shortcut')
    token = secrets.token_hex(3)
    require(match(run(b'echo ' + token.encode(), 'echo'), 74, 49, token, 26), 'guest echo')
    require(match(run(b'uname -sr', 'linux'), 74, 67, 'Linux 6.18.67', 26), 'uname')
    menu = click(24, 318, 'menu')
    require(match(menu, 11, 131, 'Tria Desktop', 0), 'launcher')
    step(b'c')
    require(match(step(b'\r', 'calc'), 87, 36, 'Calc', 0), 'menu activation')
    for c in b'27+3':
        step(bytes([c]))
    require(match(step(b'='), 88, 65, '30', 26, 2), 'calculator')
    mini = click(363, 39, 'minimized')
    require(match(mini, 73, 24, 'Term', 0) and match(mini, 134, 313, 'Calc', 13),
            'minimize and focus')
    require(match(click(140, 315, 'restore'), 88, 65, '30', 26, 2), 'task restore')
    require(match(click(378, 40, 'maximized'), 7, 33, '30', 26, 2), 'maximize')
    click(460, 7)
    tiled = click(332, 315, 'tiled')
    require(match(tiled, 6, 4, 'Term', 13) and match(tiled, 250, 4, 'Calc', 0)
            and match(tiled, 321, 313, 'Tile', 22), 'taskbar layout switch')
    require(match(step(b'\x1b!t', 'floating'), 88, 65, '30', 26, 2), 'float again')
    peek = click(481, 315, 'peek')
    require(peek[:308*WIDTH] == first[:308*WIDTH], 'show desktop')
    prefs = click(30, 170, 'settings')
    require(match(prefs, 160, 93, 'Desktop settings', 0), 'settings')
    click(195, 131)
    dawn = step(b'\x1b\x1b', 'lagoon')
    require(dawn[129*WIDTH+306] == 26 and dawn[308*WIDTH] == 17, 'theme change')
    step(b'\x1b!,')
    click(182, 168)
    plain = step(b'\x1b\x1b', 'solid')
    require(plain[129*WIDTH+306] == 4, 'solid wallpaper')
    require(match(step(b'\x1b^d', 'back'), 88, 65, '30', 26, 2), 'lost calculator state')
    require(match(step(b'\x1b!\t', 'cycle'), 74, 49, token, 26), 'lost terminal state')
    require(match(step(b'\x1b^e', 'confirm'), 160, 126, 'End TDE session?', 0), 'logout')
    require(match(step(b'\x1b\x1b'), 74, 49, token, 26), 'cancel logout')
    step(b'\x1b^e')
    require(not any(click(270, 169, 'closed')), 'stale display')
    while not uart.endswith(PROMPT):
        receive()
    send(b'echo $?\r')
    receive()
    while not uart.endswith(PROMPT):
        receive()
    require(uart.endswith(b'echo $?\n0\nksh$ '), 'TDE exit status')
    send(b'\x1d')
    require(vm.wait(timeout=10) == 130, 'VM exit')
    return dict(frames=shots, token=token)
