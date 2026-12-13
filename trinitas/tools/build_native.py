# SPDX-License-Identifier: EUPL-1.2
"""Compile actual native T27 components and run freestanding VM harnesses."""
from pathlib import Path
import json
import hashlib
import os
import re
import subprocess

ROOT = Path(__file__).resolve().parents[1]
PROJECT = ROOT.parent
GROUPS = {
    'klibc': (['klibc/include'], ['klibc/src/string.c', 'klibc/src/arena.c', 'klibc/src/io.c'], 'klibc/tests/native_klibc.c'),
    'ksh': (['ksh/include'], ['ksh/src/parser.c'], 'ksh/tests/native_parser.c'),
    'kutils': (['kutils/include'], ['kutils/src/text.c'], 'kutils/tests/native_utils.c'),
    'klogin': (['klogin/include'], ['klogin/src/account.c'], 'klogin/tests/native_account.c'),
}


def main():
    temporary = ROOT / 'build/tmp'
    temporary.mkdir(parents=True, exist_ok=True)
    os.environ['TMPDIR'] = str(temporary)
    results = []
    (ROOT / 'build/native').mkdir(parents=True, exist_ok=True)
    (ROOT / 'build/native/results.json').unlink(missing_ok=True)
    for group, (includes, sources, harness) in GROUPS.items():
        build = ROOT / 'build/native' / group
        build.mkdir(parents=True, exist_ok=True)
        with (build / 'test.log').open('w') as log:
            def run(command):
                command = [str(c) for c in command]
                log.write(repr(command) + '\n')
                log.flush()
                result = subprocess.run(command, cwd=ROOT, text=True, stdout=subprocess.PIPE,
                                        stderr=subprocess.STDOUT, timeout=60)
                log.write(result.stdout)
                log.flush()
                if result.returncode:
                    raise RuntimeError('native command failed; see ' + str(log.name))
                return result.stdout
            objects = []
            for i, source in enumerate([harness] + sources):
                assembly, obj = build / f'{i}.s', build / f'{i}.k3o'
                command = ['python3', PROJECT / 'tools/k3native.py', ROOT / source,
                           '--link-symbols', '--stack', '5900', '-o', assembly]
                for include in includes:
                    command += ['-I', ROOT / include]
                if i:
                    command += ['--library']
                run(command)
                run([PROJECT / 'build/k3asm', '-r', assembly, '-o', obj])
                objects.append(obj)
            for base in [1000000, 3812798743493]:
                image = build / f'{base}.k3b'
                run(['python3', PROJECT / 'tools/k3ld.py', '--base', base, *objects, '-o', image])
                output = run([PROJECT / 'build/k3vm', '--stack', '5900', '-d', image])
                if 'status=halted' not in output or not re.search(r'\br0\s*=\s*42\b', output) or 'fault' in output.lower():
                    raise RuntimeError('native harness failed; see ' + str(log.name))
                results.append({'component': group, 'base': base, 'r0': 42, 'execution': 'standalone-VM',
                                'source_sha256': {name: hashlib.sha256((ROOT / name).read_bytes()).hexdigest() for name in [harness] + sources}})
                print('NATIVE VM PASS', group, base, flush=True)
    (ROOT / 'build/native/results.json').write_text(json.dumps(results, indent=2) + '\n')


if __name__ == '__main__':
    main()
