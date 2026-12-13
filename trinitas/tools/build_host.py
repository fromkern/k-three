# SPDX-License-Identifier: EUPL-1.2
"""Build explicitly host-only Trinitas reference frontends, no target fallback."""
from pathlib import Path
import argparse
import os
import shlex
import subprocess

ROOT = Path(__file__).resolve().parents[1]
KINIT = ['kinit/src/' + name + '.c' for name in ['config', 'dependency', 'lifecycle', 'engine']]
PROGRAMS = {
    'kinit-check': (['kinit/include'], KINIT + ['kinit/src/main.c']),
    'kctl': (['kinit/include'], ['kinit/src/ipc.c', 'kinit/kctl/main.c']),
    'ksh': (['ksh/include'], ['ksh/src/parser.c', 'ksh/src/host_main.c']),
    'kutils': (['kutils/include'], ['kutils/src/text.c', 'kutils/src/host_main.c']),
    'kfetch': ([], ['kfetch/src/host_main.c']),
    'klogin': (['klogin/include'], ['klogin/src/account.c', 'klogin/src/host_main.c']),
}
APPLETS = 'ls cat echo pwd mkdir rm cp mv touch head tail grep wc env uname sleep clear true false'.split()


def flags(sanitize=False):
    result = ['-std=c11', '-Wall', '-Wextra', '-Wpedantic', '-Werror', '-g', '-O1' if sanitize else '-O2']
    if sanitize:
        result += ['-fsanitize=address,undefined', '-fno-omit-frame-pointer', '-fno-pie', '-no-pie']
    return result


def compiler():
    return shlex.split(os.environ.get('CC', 'cc'))


def prepare():
    temporary = ROOT / 'build/tmp'
    temporary.mkdir(parents=True, exist_ok=True)
    os.environ['TMPDIR'] = str(temporary)


def build(sanitize=False):
    prepare()
    output = ROOT / 'build' / ('host-sanitize' if sanitize else 'host')
    output.mkdir(exist_ok=True)
    logs = ROOT / 'build/logs'
    logs.mkdir(exist_ok=True)
    suffix = '-sanitize' if sanitize else ''
    with (logs / ('build-host' + suffix + '.log')).open('w') as log:
        for name, (includes, sources) in PROGRAMS.items():
            command = compiler() + flags(sanitize) + ['-I' + path for path in includes] + sources + ['-o', str(output / name)]
            log.write('HOST BUILD ' + repr(command) + '\n')
            log.flush()
            subprocess.run(command, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
    applets = output / 'bin'
    applets.mkdir(exist_ok=True)
    for name in APPLETS:
        link = applets / name
        if link.is_symlink():
            link.unlink()
        link.symlink_to('../kutils')
    print('HOST BUILD PASS', output)
    return output


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sanitize', action='store_true')
    build(parser.parse_args().sanitize)
