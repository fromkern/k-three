# SPDX-License-Identifier: EUPL-1.2
"""Live KNet probes. Only the guest constructs and delivers the replies."""
from collections import Counter
import re
import runpy
import stat
import sys

from t27fs_media import CELLS, SECTOR_BYTES, record, sector, write_image
from test_trinitas_boot import ROOT, require


def raw_probe_disk(work, output):
    """Place a standalone test executable on disposable media, outside /init."""
    sys.path.insert(0, str(ROOT/'linux/scripts'))
    from t27_processes import compile_user, read_object, link, PAGE_CELLS

    obj = compile_user(ROOT/'tests/linux/knet_raw.c', output/'raw.o')
    start = read_object(work/'user/klibc/src/start.k3o')
    base = 3**16
    cells, entry, _ = link([start, obj], base, 'start')
    cells.extend([0] * (-len(cells) % PAGE_CELLS))
    executable = runpy.run_path(str(ROOT/'linux/scripts/make-t27-initramfs.py'))['executable']
    data = executable(dict(base=base, entry=entry, text_cells=len(cells), cells=cells))
    blocks = [bytes(SECTOR_BYTES)] * 6561
    first = 347
    links = [0] * first + [-1] * (len(blocks) - first)
    blocks[1] = record('knet-raw', len(data), first, mode=stat.S_IFREG + 0o755)
    for i in range(0, len(data), CELLS):
        index = first + i // CELLS
        blocks[index] = sector(data[i:i + CELLS])
        links[index] = index + 1 if i + CELLS < len(data) else 0
    disk = output/'probe.k3d'
    write_image(disk, 2, 243, blocks, links)
    return disk


def knet_commands(run):
    def expect(cmd, status=0):
        text = run(cmd)
        code = run(b'echo $?')
        require(code == str(status).encode()+b'\n', f'{cmd!r} status {code!r}: {text!r}')
        return text

    def ping(cmd, address, payload, count, verbose=False):
        lines = expect(cmd).decode('ascii').splitlines()
        require(len(lines) == count + 1 + verbose, f'wrong reply count: {lines!r}')
        for seq, line in enumerate(lines[:count], 1):
            prefix = f'{payload+8} bytes from {address}: icmp_seq={seq} ttl=64 '
            require(re.fullmatch(re.escape(prefix) + r'time(?:<1 tick|=[1-9]\d* ms)', line),
                    'unexpected ICMP response: ' + line)
        noun = 'packet' if count == 1 else 'packets'
        require(lines[count] == f'{count} {noun} transmitted, {count} received', 'ping summary')
        if verbose:
            require(lines[-1] == f'lo tx={2*count} rx={2*count} requests={count} replies={count}',
                    'incorrect loopback counters')

    ping(b'ping 127.0.0.1', '127.0.0.1', 56, 1)
    ping(b'ping -v -c 3 -s 27 127.0.0.2', '127.0.0.2', 27, 3, True)
    ping(b'ping -s 701 127.0.0.1', '127.0.0.1', 701, 1)
    ping(b'ping -s 0 127.0.0.1', '127.0.0.1', 0, 1)
    require(expect(b'ping 192.0.2.1', 1) == b'ping: network unreachable\n', 'nonlocal route')
    for args in (b'256.1.2.3', b'127.0.0', b'-s 702 127.0.0.1', b'-c 0 127.0.0.1'):
        require(expect(b'ping ' + args, 2).startswith(b'usage: ping '), 'invalid arguments')
    ping(b'run ping -v 127.0.0.1', '127.0.0.1', 56, 1, True)
    require(not expect(b'/data/knet-raw'), 'unexpected output from raw packet test')
    return {'echoes': 7, 'raw_vector_cells': 37}


def knet_symbols(out, init, box):
    keys = ('init', 'open', 'write', 'ipv4_output', 'lo_xmit', 'ipv4_input',
            'icmp_input', 'read', 'ioctl', 'release')
    wanted = {'fn_knet_' + k for k in keys}
    addresses = {}
    for line in (out/'System.map').read_text().splitlines():
        address, kind, name = line.split()
        if name in wanted:
            require(kind.lower() == 't' and name not in addresses, 'ambiguous ' + name)
            addresses[name] = int(address, 16)
    require(set(addresses) == wanted, 'missing kernel network symbols')
    addresses['shell_ping'] = init['exports']['fn_knet_ping']
    addresses['kbox_ping'] = box['exports']['fn_knet_ping']
    require(len(set(addresses.values())) == len(addresses), 'ambiguous network PCs')
    return addresses


def verify_knet(path, names, executed):
    lookup = {pc: name for name, pc in names.items()}
    events = []
    apps = {}
    previous = 0
    for line in path.read_text().splitlines():
        fields = dict(item.split('=', 1) for item in line.split())
        step = int(fields['fetched'])
        require(previous < step <= executed, 'invalid execution order')
        previous = step
        name = lookup.get(int(fields['pc']), '')
        mode, asid = fields['after_mode'], int(fields['after_asid'])
        if name.endswith('_ping'):
            require(mode == 'user' and asid > 0, 'ping did not run in userspace')
            apps.setdefault(name, set()).add(asid)
        if name.startswith('fn_knet_'):
            require(mode == 'kernel' and not asid, 'KNet outside kernel')
            events.append(name[len('fn_knet_'):])
    require(len(apps) == 2 and apps['shell_ping'].isdisjoint(apps['kbox_ping']),
            'missing separate console and exec applet')
    traversal = ['lo_xmit', 'ipv4_input', 'icmp_input']
    exchange = ['write', 'ipv4_output'] + traversal * 2 + ['read']
    expected = ['init']
    for count, verbose in [(1, False), (3, True), (1, False), (1, False),
                           (0, False), (1, True)]:
        expected.append('open')
        expected.extend(exchange * count if count else ['write', 'ipv4_output'])
        if verbose:
            expected.append('ioctl')
        expected.append('release')
    require(events[:len(expected)] == expected, 'unexpected packet path: ' + repr(events))
    raw = events[len(expected):]
    require(raw.count('open') == raw.count('release') == 2 and raw.count('read') == 5 and
            raw.count('write') == 8, 'missing raw packet checks')
    return dict(Counter(events))
