# SPDX-License-Identifier: EUPL-1.2
"""Trinitas host regression suite; host results never imply target execution."""
from pathlib import Path
import argparse
import importlib.util
import os
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('host_builder', ROOT / 'tools/build_host.py')
builder = importlib.util.module_from_spec(spec)
spec.loader.exec_module(builder)
GROUPS = {
    'program': (['kutils/include','klibc/include'], ['klibc/src/runtime.c','klibc/src/entry.c','kutils/src/program.c','kutils/src/app.c','kutils/src/text.c','klibc/src/string.c','klibc/src/io.c','kutils/tests/test_program.c']),
    'runtime': (['klibc/include'], ['klibc/src/runtime.c', 'klibc/tests/test_runtime.c']),
    'entry': (['klibc/include'], ['klibc/src/runtime.c', 'klibc/src/entry.c', 'klibc/tests/entry_fixture.c', 'klibc/tests/test_entry.c']),
    'executor': (['ksh/include'], ['ksh/src/parser.c', 'ksh/src/execute.c', 'ksh/src/host_exec.c', 'ksh/tests/test_executor.c']),
    'kutils_app': (['kutils/include','klibc/include'], ['kutils/src/app.c','kutils/src/text.c','klibc/src/string.c','klibc/src/io.c','kutils/tests/test_app.c']),
    'boot': (['kinit/include'], ['kinit/src/boot.c','kinit/tests/test_boot.c']),
    'klibc': (['klibc/include'], ['klibc/src/string.c', 'klibc/src/arena.c', 'klibc/src/io.c', 'klibc/tests/test_klibc.c']),
    'ksh': (['ksh/include'], ['ksh/src/parser.c', 'ksh/tests/test_parser.c']),
    'kutils': (['kutils/include'], ['kutils/src/text.c', 'kutils/tests/test_text.c']),
    'klogin': (['klogin/include'], ['klogin/src/account.c', 'klogin/tests/test_account.c']),
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sanitize', action='store_true')
    parser.add_argument('--group', action='append', choices=GROUPS)
    args = parser.parse_args()
    builder.prepare()
    output = ROOT / 'build' / ('host-sanitize' if args.sanitize else 'host')
    logs = ROOT / 'build/logs'
    logs.mkdir(parents=True, exist_ok=True)
    environment = dict(os.environ)
    if args.sanitize:
        environment['ASAN_OPTIONS'] = 'detect_leaks=1:halt_on_error=1'
        environment['UBSAN_OPTIONS'] = 'halt_on_error=1:print_stacktrace=1'
    suffix = '-sanitize' if args.sanitize else ''
    selected = {name: GROUPS[name] for name in args.group} if args.group else GROUPS
    for name, (includes, sources) in selected.items():
        executable = output / ('test_' + name)
        with (logs / (name + suffix + '.log')).open('w') as log:
            command = builder.compiler() + builder.flags(args.sanitize) + ['-I' + path for path in includes] + sources + ['-o', executable]
            subprocess.run(command, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
            subprocess.run([executable], cwd=ROOT, stdout=log, stderr=subprocess.STDOUT,
                           check=True, timeout=30, env=environment)
        print('HOST UNIT PASS', name + suffix, flush=True)
    if args.group:
        return
    integrations = {
        'ksh-integration': [sys.executable, 'ksh/tests/test_host.py', output / 'ksh'],
        'kutils-integration': [sys.executable, 'kutils/tests/test_host.py', output / 'kutils', output / 'kfetch'],
        'rootfs': [sys.executable, 'tests/test_rootfs.py'],
    }
    for name, command in integrations.items():
        with (logs / (name + suffix + '.log')).open('w') as log:
            subprocess.run(command, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT,
                           check=True, timeout=60, env=environment)
        print('HOST INTEGRATION PASS', name + suffix, flush=True)
    result = subprocess.run([output / 'kctl', 'status'], capture_output=True, env=environment)
    assert result.returncode == 3 and b'unavailable' in result.stderr
    result = subprocess.run([output / 'klogin'], capture_output=True, env=environment)
    assert result.returncode == 3 and b'denied' in result.stderr
    result = subprocess.run([output / 'ksh', '-c', 'echo Trinitas | grep Trinitas'],
                            env={**environment, 'PATH': str(output / 'bin')}, capture_output=True, text=True)
    assert result.returncode == 0 and result.stdout.strip() == 'Trinitas', result
    print('HOST ECOSYSTEM PASS shell+multicall pipeline; unavailable transport/login reject', flush=True)


if __name__ == '__main__':
    main()
