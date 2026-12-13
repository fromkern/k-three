# SPDX-License-Identifier: EUPL-1.2
"""Compile actual native T27 components and run freestanding VM harnesses."""
from pathlib import Path
import json
import argparse
import hashlib
import os
import re
import subprocess

ROOT = Path(__file__).resolve().parents[1]
PROJECT = ROOT.parent
GROUPS = {
    'program': (['kutils/include','klibc/include'], ['klibc/src/runtime.c','klibc/src/entry.c','kutils/src/program.c','kutils/src/app.c','kutils/src/text.c','klibc/src/string.c','klibc/src/io.c'], 'kutils/tests/native_program.c'),
    'runtime': (['klibc/include'], ['klibc/src/runtime.c'], 'klibc/tests/native_runtime.c'),
    'entry': (['klibc/include'], ['klibc/src/runtime.c','klibc/src/entry.c','klibc/tests/entry_fixture.c'], 'klibc/tests/entry_loader.s'),
    'executor': (['ksh/include'], ['ksh/src/parser.c','ksh/src/execute.c'], 'ksh/tests/native_executor.c'),
    'kutils_app': (['kutils/include','klibc/include'], ['kutils/src/app.c','kutils/src/text.c','klibc/src/string.c','klibc/src/io.c'], 'kutils/tests/native_app.c'),
    'boot': (['kinit/include'], ['kinit/src/boot.c'], 'kinit/tests/native_boot.c'),
    'klibc': (['klibc/include'], ['klibc/src/string.c', 'klibc/src/arena.c', 'klibc/src/io.c'], 'klibc/tests/native_klibc.c'),
    'ksh': (['ksh/include'], ['ksh/src/parser.c'], 'ksh/tests/native_parser.c'),
    'kutils': (['kutils/include'], ['kutils/src/text.c'], 'kutils/tests/native_utils.c'),
    'klogin': (['klogin/include'], ['klogin/src/account.c'], 'klogin/tests/native_account.c'),
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--group', action='append', choices=GROUPS)
    args = parser.parse_args()
    selected = {name: GROUPS[name] for name in args.group} if args.group else GROUPS
    temporary = ROOT / 'build/tmp'
    temporary.mkdir(parents=True, exist_ok=True)
    os.environ['TMPDIR'] = str(temporary)
    results = []
    (ROOT / 'build/native').mkdir(parents=True, exist_ok=True)
    result_path = ROOT / 'build/native' / ('results-targeted.json' if args.group else 'results.json')
    result_path.unlink(missing_ok=True)
    for group, (includes, sources, harness) in selected.items():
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
                if source.endswith('.s'):
                    assembly = ROOT / source
                else:
                    run(command)
                run([PROJECT / 'build/k3asm', '-r', assembly, '-o', obj])
                objects.append(obj)
            for base in [1000000, 3812798743493]:
                image = build / f'{base}.k3b'
                run(['python3', PROJECT / 'tools/k3ld.py', '--base', base, *objects, '-o', image])
                output = run([PROJECT / 'build/k3vm', '--stack', '5900', '-d', image])
                if ('status=halted' not in output or not re.search(r'\br0\s*=\s*42\b', output)
                    or not re.search(r'\br7\s*=\s*5900\b', output) or 'fault' in output.lower()):
                    raise RuntimeError('native harness failed; see ' + str(log.name))
                results.append({'component': group, 'base': base, 'r0': 42, 'execution': 'standalone-VM',
                                'source_sha256': {str(path.relative_to(ROOT)): hashlib.sha256(path.read_bytes()).hexdigest()
                                    for path in sorted(set([ROOT / name for name in [harness] + sources]
                                        + [header for include in includes for header in (ROOT / include).glob('*.h')]
                                        + list((ROOT / harness).parent.glob('*.h'))))}})
                print('NATIVE VM PASS', group, base, flush=True)
    result_path.write_text(json.dumps(results, indent=2) + '\n')


if __name__ == '__main__':
    main()
