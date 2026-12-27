#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Check the T27X selector table and the real Kbuild dispatcher relocations."""
import argparse
import json
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from k3ld import read_object


def selectors(headers):
    table = {}
    for header in headers:
        for name, value in re.findall(r'^#define\s+__NR_(\w+)\s+(\d+)\b',
                                      header.read_text(), re.M):
            if name == 'syscalls':
                continue
            if name in table or int(value) in table.values():
                raise ValueError('duplicate syscall name or selector: ' + name)
            table[name] = int(value)
    return table


def audit(work):
    arch = work/'source/arch/k3'
    out = work/'out'
    config = (out/'.config').read_text().splitlines()
    if 'CONFIG_K3_INITRAMFS=y' not in config:
        raise ValueError('requires the T27X initramfs configuration')
    uapi = arch/'include/uapi/asm'
    declared = selectors(uapi.glob('*.h'))
    internal = selectors([arch/'include/asm/unistd.h', *uapi.glob('k3_*.h')])
    if declared != internal:
        raise ValueError('kernel and UAPI disagree on syscall numbers')
    source = (arch/'kernel/sys_k3.c').read_text()
    switch = source.partition('long k3_dispatch_linux_syscall(')[2]
    body, default, _ = switch.partition('default: return -ENOSYS;')
    if not default or '#else' in body:
        raise ValueError('missing native syscall switch or ENOSYS fallback')
    cases = re.findall(r'case\s+__NR_(\w+)\s*:', body)
    if len(cases) != len(set(cases)) or set(cases) - declared.keys():
        raise ValueError('duplicate or undeclared syscall route')
    missing = {'k3_entropy'}
    if 'CONFIG_BLOCK=y' not in config:
        missing.update(('ioprio_get', 'ioprio_set'))
    if 'CONFIG_NUMA=y' not in config:
        missing.update(('mbind', 'get_mempolicy', 'set_mempolicy'))
    unavailable = declared.keys() - set(cases)
    if unavailable != missing:
        raise ValueError('unexpected syscall availability: ' + str(sorted(unavailable ^ missing)))

    expected = {'fn_' + name for name in re.findall(r'\b(sys_\w+)\(', body)}
    obj = read_object(out/'arch/k3/kernel/sys_k3.o')
    linked = {r['symbol'] for r in obj['relocations']
              if (r['symbol'] or '').startswith('fn_sys_')}
    if not linked or expected != linked:
        raise ValueError('syscall relocation mismatch: ' + str(sorted(expected ^ linked)))
    strong = {}
    for line in (out/'System.map').read_text().splitlines():
        address, kind, name = line.split()
        if kind == 'T':
            strong[name] = int(address, 16)
    exports = json.loads((out/'vmlinux.map.json').read_text())['exports']
    for name in linked:
        if name not in strong or strong[name] != exports.get(name):
            raise ValueError('missing or weak syscall implementation: ' + name)
    return dict(declared=len(declared), routes=len(cases), strong_handlers=len(linked),
                unavailable=sorted(unavailable))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--workdir', type=Path, required=True)
    try:
        print(json.dumps(audit(parser.parse_args().workdir)))
    except (KeyError, ValueError, OSError) as exc:
        sys.exit('Linux syscall audit: ' + str(exc))
