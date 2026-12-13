# SPDX-License-Identifier: EUPL-1.2
"""Actual native T27 object generation and VM execution, not a Linux boot."""
from pathlib import Path
import json
import os
import re
import subprocess

ROOT = Path(__file__).resolve().parents[1]
PROJECT = ROOT.parents[1]
GROUPS = {
    'config': ['config', 'dependency'],
    'lifecycle': ['lifecycle'],
    'engine': ['config', 'dependency', 'lifecycle', 'engine'],
    'logging_ipc': ['logging', 'ipc'],
}


def main():
    temporary = ROOT / 'build' / 'tmp'
    temporary.mkdir(parents=True, exist_ok=True)
    os.environ['TMPDIR'] = str(temporary)
    build = ROOT / 'build' / 'native'
    build.mkdir(parents=True, exist_ok=True)
    results = []
    for group, modules in GROUPS.items():
        with (build / (group + '.log')).open('w') as log:
            def run(command):
                log.write(repr([str(c) for c in command]) + '\n')
                log.flush()
                result = subprocess.run([str(c) for c in command], cwd=ROOT,
                                        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                        text=True, timeout=60)
                log.write(result.stdout)
                log.flush()
                if result.returncode:
                    raise RuntimeError(f'{group}: command failed; see {log.name}')
                return result.stdout
            objects = []
            for name, source in [('harness_' + group, ROOT / 'tests' / ('native_' + group + '.c'))] + [
                    (module, ROOT / 'src' / (module + '.c')) for module in modules]:
                assembly = build / (name + '.s')
                obj = build / (name + '.k3o')
                command = ['python3', PROJECT / 'tools/k3native.py', source,
                           '-I', ROOT / 'include', '--link-symbols', '--stack', '5900',
                           '-o', assembly]
                if not name.startswith('harness_'):
                    command += ['--library']
                run(command)
                run([PROJECT / 'build/k3asm', '-r', assembly, '-o', obj])
                objects.append(obj)
            for base in [1000000, 3812798743493]:
                image = build / (group + '-' + str(base) + '.k3b')
                run(['python3', PROJECT / 'tools/k3ld.py', '--base', base, *objects, '-o', image])
                output = run([PROJECT / 'build/k3vm', '--stack', '5900', '-d', image])
                # VM exit status alone does not reflect main's return value.
                if not re.search(r'\br0\s*=\s*42\b', output):
                    raise RuntimeError(f'{group}: native result not42; see {log.name}')
                if 'status=halted' not in output or 'fault' in output.lower():
                    raise RuntimeError(f'{group}: VM did not finish cleanly; see {log.name}')
                results.append({'group': group, 'base': base, 'r0': 42})
                print('NATIVE PASS', group, 'base', base)
    (build / 'results.json').write_text(json.dumps(results, indent=2) + '\n')


if __name__ == '__main__':
    main()
