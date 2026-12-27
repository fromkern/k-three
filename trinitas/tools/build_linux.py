# SPDX-License-Identifier: EUPL-1.2
"""Link Trinitas kinit, ksh, kutils and kfetch for the Linux T27 executable loader."""
from pathlib import Path
import json
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
PROJECT = ROOT.parent
BUILD = ROOT / 'build/linux'
sys.path.insert(0, str(PROJECT / 'tools'))
from k3ld import link, read_object, PAGE_CELLS

BASE = 3**16
STORAGE = 'ksh/src/storage.c'
SOURCES = [
    'klibc/src/start.s', 'klibc/src/entry.c', 'klibc/src/runtime.c',
    'klibc/src/io.c', 'klibc/src/string.c', 'klibc/src/linux.c', 'klibc/src/stat.c',
    'kinit/src/boot.c', 'kinit/src/linux.c', 'ksh/src/parser.c',
    'ksh/src/console.c', 'ksh/src/directory.c', 'ksh/src/files.c', 'ksh/src/listing.c',
    'kutils/src/app.c', 'kutils/src/text.c', 'kutils/src/system.c',
    'kfetch/src/linux.c', STORAGE,
]


def compile_source(source):
    path = BUILD / source
    path.parent.mkdir(parents=True, exist_ok=True)
    assembly = ROOT / source
    if source.endswith('.c'):
        assembly = path.with_suffix('.s')
        subprocess.run([sys.executable, PROJECT / 'tools/k3native.py', ROOT / source,
                        '--library', '--link-symbols', '-DTRINITAS_LINUX=1',
                        '-Iklibc/include', '-Ikinit/include', '-Iksh/include',
                        '-Ikutils/include', '-Ikfetch/include',
                        '-I../linux/arch/k3/include/uapi',
                        '-o', assembly], cwd=ROOT, check=True)
        if source == STORAGE:
            assembly.write_text(f'.align {PAGE_CELLS}\n' + assembly.read_text())
    obj = path.with_suffix('.k3o')
    subprocess.run([PROJECT / 'build/k3asm', '-r', assembly, '-o', obj], check=True)
    return read_object(obj)


def main():
    objects = [compile_source(source) for source in SOURCES]
    cells, entry, layout = link(objects, BASE, 'start')
    text_cells = layout['exports']['g_shell_env'] - BASE
    if (entry != BASE or text_cells % PAGE_CELLS or
            not 0 < text_cells < len(cells) or any(cells[text_cells:]) or
            layout['modules'][-1]['base'] != BASE + text_cells):
        raise ValueError('expected RX entry and page-aligned, zero-filled RW storage')
    image = dict(base=BASE, entry=entry, text_cells=text_cells, cells=cells)
    (BUILD / 'init.map.json').write_text(json.dumps(layout, indent=2) + '\n')
    (BUILD / 'init.json').write_text(json.dumps(image) + '\n')
    print(f'Trinitas Linux /init at {entry}, {text_cells} RX and {len(cells)-text_cells} RW cells')


if __name__ == '__main__':
    main()
