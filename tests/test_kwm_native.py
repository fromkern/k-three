#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Exercise the actual T27X desktop objects at both T27 pointer polarities."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'linux/scripts'))
from t27_processes import compile_user


def run(*args):
    return subprocess.run(args, check=True, timeout=60, stdout=subprocess.PIPE, text=True).stdout


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--workdir', type=Path, required=True)
    user = parser.parse_args().workdir.resolve()/'user'
    asm = os.environ.get('K3ASM', ROOT/'build/k3asm')
    vm = os.environ.get('K3VM', ROOT/'build/k3vm')
    units = ['kwm_main', 'kwm_shell', 'kwm_files', 'kwm_info', 'kwm_calc', 'kwm_draw',
             'kweb_html', 'kweb', 'kwm_tree', 'kwm_i3', 'tde', 'tde_art',
             'kwm', 'kwm_storage', 'shell/kfetch', 'kutils/src/system',
             'klibc/src/start', 'klibc/src/io', 'klibc/src/linux', 'klibc/src/string',
             'klibc/src/stat']
    objects = [user/(unit+'.k3o') for unit in units]
    with tempfile.TemporaryDirectory() as directory:
        tmp = Path(directory)
        compile_user(ROOT/'tests/linux/kwm_native.c', tmp/'probe.o')
        for entry in ('kwm_validate', 'kwm_tree_validate',
                      'kwm_page_reuse', 'kwm_folder_reuse', 'tde_validate'):
            (tmp/'entry.s').write_text(f'.global _start\n.extern fn_{entry}\n'
                                       f'_start: call fn_{entry}\nhalt\n')
            run(asm, '-r', tmp/'entry.s', '-o', tmp/'entry.o')
            for address in (1000000, (3**27-1)//2+1000):
                image = tmp/'probe.k3b'
                run(sys.executable, ROOT/'tools/k3ld.py', '--assembler', asm,
                    '--base', str(address), tmp/'entry.o', tmp/'probe.o', *objects, '-o', image)
                stack = 2743 * 729
                dump = run(vm, '--control', '--no-syscalls', '--stack', str(stack), '-d', image)
                for token in ('r0 = 0\n', f'r7 = {stack}\n', 'status=halted '):
                    if token not in dump:
                        raise AssertionError(dump[:640])
                print('PASS:', entry, 'at', address)


if __name__ == '__main__':
    main()
