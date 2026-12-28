# SPDX-License-Identifier: EUPL-1.2
"""Host verification, never evidence of native Linux execution."""
from pathlib import Path
import argparse
import os
import subprocess

ROOT = Path(__file__).resolve().parents[1]
GROUPS = {
    'config': ['src/config.c', 'src/dependency.c'],
    'unit_file': ['-I../klibc/include', '-I../../linux/arch/k3/include/uapi',
                  'linux/unit_file.c', 'src/config.c', '../klibc/src/string.c'],
    'lifecycle': ['src/lifecycle.c'],
    'logging_ipc': ['src/logging.c', 'src/ipc.c'],
    'process': ['src/platform/host_process.c'],
    'engine': ['src/config.c', 'src/dependency.c', 'src/lifecycle.c', 'src/engine.c'],
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sanitize', action='store_true')
    args = parser.parse_args()
    suffix = '-sanitize' if args.sanitize else ''
    temporary = ROOT / 'build' / 'tmp'
    temporary.mkdir(parents=True, exist_ok=True)
    os.environ['TMPDIR'] = str(temporary)
    build = ROOT / 'build'
    logs = build / 'logs'
    logs.mkdir(parents=True, exist_ok=True)
    for name, sources in GROUPS.items():
        output = build / ('test_' + name + suffix)
        command = [os.environ.get('CC', 'cc'), '-std=c11', '-Wall', '-Wextra',
                   '-Wpedantic', '-Werror', '-Iinclude', '-g', '-O1']
        if args.sanitize:
            command += ['-fsanitize=address,undefined', '-fno-omit-frame-pointer', '-fno-pie', '-no-pie']
        command += sources + ['tests/test_' + name + '.c', '-o', str(output)]
        with (logs / (name + suffix + '.log')).open('w') as log:
            log.write('HOST TEST\n' + repr(command) + '\n')
            log.flush()
            subprocess.run(command, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
            environment = dict(os.environ)
            if args.sanitize:
                environment['ASAN_OPTIONS'] = 'detect_leaks=1:halt_on_error=1'
                environment['UBSAN_OPTIONS'] = 'halt_on_error=1:print_stacktrace=1'
            subprocess.run([str(output)], cwd=ROOT, stdout=log,
                           stderr=subprocess.STDOUT, check=True, timeout=30, env=environment)
        print('HOST PASS', name + suffix)


if __name__ == '__main__':
    main()
