#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Exercise real upstream library objects and their providers in an isolated VM unit test.

Run after audit-native-link.py --build --large-image. The test entry and
its stack belong only to this executable. This does not test kernel entry.
"""
import argparse
import json
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--workdir', type=Path, required=True)
    args = parser.parse_args()
    work = args.workdir.resolve()
    source, out = work/'source', work/'out'
    audit = json.loads((work/'boot-link.json').read_text())
    if audit['kbuild_exit'] or audit['link_error'] or not audit['layout']:
        raise ValueError('a successful selected object audit is required')
    units = [out/unit for unit in audit['objects']]
    if not all(p.resolve().is_relative_to(out) and p.suffix == '.o' for p in units):
        raise ValueError('unexpected Kbuild object path')
    if not {'lib/base64.o', 'lib/earlycpio.o', 'lib/iomap_copy.o', 'lib/iomem_copy.o',
            'lib/clz_ctz.o', 'lib/memweight.o'} <= set(audit['objects']):
        raise ValueError('missing upstream library providers')
    fixture = source/'arch/k3/lib/k3-archive-codecs.c'
    if not fixture.resolve().is_relative_to(source) or fixture.is_symlink():
        raise ValueError('unsafe fixture destination')
    data = (ROOT/'tests/linux'/fixture.name).read_bytes()
    if fixture.exists() and fixture.read_bytes() != data:
        raise ValueError('conflicting fixture in the Kbuild work directory')
    if not fixture.exists():
        fixture.write_bytes(data)
    subprocess.run(['make', '-C', source, 'O='+str(out), 'ARCH=k3',
                    'CC='+str(ROOT/'tools/k3-linux-cc'), 'LD='+str(ROOT/'tools/k3-linux-ld'),
                    'arch/k3/lib/k3-archive-codecs.o'], check=True, timeout=180)
    with tempfile.TemporaryDirectory(dir=work) as directory:
        tmp = Path(directory)
        src, entry, image = tmp/'unit.s', tmp/'unit.o', tmp/'unit.k3b'
        src.write_text('.global unit_test\n.extern fn_main\nunit_test: call fn_main\nhalt\n')
        subprocess.run([ROOT/'build/k3asm', '-r', src, '-o', entry], check=True, timeout=180)
        for base in (3**13, (3**21 // 2 + 1) * 729):
            subprocess.run([sys.executable, ROOT/'tools/k3ld.py', '--large-image',
                            '--base', str(base), '--entry', 'unit_test', *units,
                            out/'arch/k3/lib/k3-archive-codecs.o', entry, '-o', image],
                           check=True, timeout=180)
            result = subprocess.run([ROOT/'build/k3vm', '--control', '--memory-limit', str(128*1024*1024),
                                     '--stack', '1000000', '-s', '100000000', '-d', image],
                                    capture_output=True, text=True, timeout=180)
            lines = result.stdout.splitlines()
            if (result.returncode or 'r0 = 42' not in lines or 'r7 = 1000000' not in lines or
                    not lines[-1].startswith('status=halted ')):
                raise ValueError(f'library test at {base}: {result.stdout} {result.stderr}')
            print('upstream library test', base, lines[-1])


if __name__ == '__main__':
    main()
