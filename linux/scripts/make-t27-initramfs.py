#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Encode the Trinitas tree and its T27 executable as native init-only cells."""
import argparse
import hashlib
import json
from pathlib import Path
import stat
import subprocess

ROOT = Path(__file__).resolve().parents[2]
TRINITAS = ROOT / 'trinitas'
PAGE = 3**6
MAX = (3**27 - 1) // 2


def executable(image):
    base, entry, text, cells = (image[key] for key in ('base', 'entry', 'text_cells', 'cells'))
    if (not all(type(i) is int for i in (base, entry, text)) or
            not isinstance(cells, list) or not 0 < text <= len(cells) <= 3**12 or
            not 0 < base <= 3**27 - 1 - 3**13 or base % PAGE or text % PAGE or
            not base <= entry < base + text or
            not all(type(x) is int and -MAX <= x <= MAX for x in cells)):
        raise ValueError('invalid T27 segment layout or cell')
    end = len(cells)
    while end > text and cells[end - 1] == 0:
        end -= 1
    # Scalar fields, including addresses, occupy exactly one native word.
    def address(value):
        return value if value <= MAX else value - 3**27
    return [*map(ord, 'T27X'), 1, address(base), address(entry), text, end, len(cells),
            *cells[:end]]


def records(tree, program):
    yield '/init', stat.S_IFREG + 0o755, executable(program)
    for path in sorted(tree.rglob('*')):
        name = '/' + path.relative_to(tree).as_posix()
        if name in ('/dev', '/root'):
            # Linux default_rootfs already supplies these and /dev/console.
            continue
        if path.is_symlink() or not (path.is_dir() or path.is_file()) or name == '/init':
            raise ValueError('unsupported rootfs entry: ' + name)
        yield name, path.stat().st_mode, [] if path.is_dir() else list(path.read_bytes())


def pack(items):
    cells = [*map(ord, 'T27R'), 1]
    files = []
    for name, mode, data in items:
        path = list(name.encode('ascii')) + [0]
        if len(path) > 256 or len(data) > 3**12 + 10:
            raise ValueError('initramfs record too large')
        cells.extend([len(path), mode, len(data), *path, *data])
        files.append(dict(path=name, mode=mode, size_cells=len(data)))
    return cells, files


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--workdir', type=Path, required=True)
    parser.add_argument('--processes', action='store_true', help='include fork/exec launcher and /bin/kbox and /bin/kwm')
    parser.add_argument('--services', action='store_true', help='run kinit as PID 1 and ksh as a supervised child')
    args = parser.parse_args()
    work = args.workdir.resolve()
    if 'CONFIG_K3_INITRAMFS=y' not in (work/'out/.config').read_text().splitlines():
        parser.error('prepare trinitas_defconfig first')
    if args.processes or args.services:
        from t27_processes import build, install_units, supervisor
        shell, kbox, kwm = build(work, args.services)
        image = shell
        if args.services:
            install_units(work)
            image = supervisor(work)
        items = list(records(work/'user/rootfs', image))
        if args.services:
            items.append(('/bin/ksh', stat.S_IFREG + 0o755, executable(shell)))
        items.append(('/bin/kbox', stat.S_IFREG + 0o755, executable(kbox)))
        items.append(('/bin/kwm', stat.S_IFREG + 0o755, executable(kwm)))
    else:
        subprocess.run(['make', '-C', TRINITAS, 'linux-init', 'rootfs'], check=True)
        image = json.loads((TRINITAS/'build/linux/init.json').read_text())
        items = records(TRINITAS/'build/rootfs', image)
    cells, files = pack(items)
    source = work/'source/arch/k3/kernel/archive.S'
    data = ('.section .init.rodata\n.global g_k3_archive\n.global g_k3_archive_end\n'
            'g_k3_archive:\n' + ''.join(f'.word {value}\n' for value in cells) +
            'g_k3_archive_end:\n').encode('ascii')
    source.write_bytes(data)
    manifest = dict(format='T27R-1', cells=len(cells), files=files,
                    assembly_sha256=hashlib.sha256(data).hexdigest())
    (work/'initramfs.json').write_text(json.dumps(manifest, indent=2) + '\n')
    print(f'Embedded {len(files)} T27 records, {len(cells)} cells in {source}')


if __name__ == '__main__':
    main()
