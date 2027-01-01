#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Exercise guest TCP, DNS and HTTP at both T27 pointer polarities without networking."""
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
    result = subprocess.run(args, timeout=60, stdout=subprocess.PIPE, text=True)
    if result.returncode:
        raise AssertionError(f'{args[0]} exit {result.returncode}: {result.stdout[:640]}')
    return result.stdout


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--workdir', type=Path, required=True)
    user = parser.parse_args().workdir.resolve()/'user'
    asm = os.environ.get('K3ASM', ROOT/'build/k3asm')
    vm = os.environ.get('K3VM', ROOT/'build/k3vm')
    units = ['klibc/src/start', 'klibc/src/io', 'klibc/src/string', 'klibc/src/linux',
             'kutils/src/app', 'kutils/src/text', 'kutils/src/system', 'klibc/src/stat',
             'ksh/src/directory', 'ksh/src/files', 'ksh/src/listing', 'ksh/src/parser',
             'shell/kfetch', 'ping', 'tls13', 'kbox', 'data']
    objects = [user/(unit+'.k3o') for unit in units]
    with tempfile.TemporaryDirectory() as directory:
        tmp = Path(directory)
        compile_user(ROOT/'tests/linux/knet_dns.c', tmp/'probe.o')
        compile_user(ROOT/'tests/linux/knet_http.c', tmp/'http.o')
        compile_user(ROOT/'tests/linux/knet_tcp.c', tmp/'tcp.o')
        for unit in ('tcp', 'dns', 'http'):
            (tmp/'entry.s').write_text(f'.global _start\n.extern fn_check_{unit}\n'
                                       f'_start: call fn_check_{unit}\nhalt\n')
            run(asm, '-r', tmp/'entry.s', '-o', tmp/'entry.o')
            for address in (1000000, (3**27-1)//2+1000):
                image = tmp/'probe.k3b'
                run(sys.executable, ROOT/'tools/k3ld.py', '--assembler', asm,
                    '--base', str(address), tmp/'entry.o', tmp/'probe.o', tmp/'http.o', tmp/'tcp.o', *objects, '-o', image)
                stack = 7 * 729  # Keep the parser and packet arrays in mapped low RAM.
                dump = run(vm, '--control', '--no-syscalls', '--stack', str(stack), '-d', image)
                for token in ('r0 = 0\n', f'r7 = {stack}\n', 'status=halted '):
                    if token not in dump:
                        raise AssertionError(dump[:640])
                print('PASS: T27', unit, 'checks at', address)


if __name__ == '__main__':
    main()
