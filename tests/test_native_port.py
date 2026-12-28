#!/usr/bin/env python3
"""Run native T27 page arithmetic as guest code; compare to Python integers."""
from pathlib import Path
import os
import random
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
CC = os.environ.get('K3CC', str(ROOT / 'build/k3cc'))
ASM = os.environ.get('K3ASM', str(ROOT / 'build/k3asm'))
VM = os.environ.get('K3VM', str(ROOT / 'build/k3vm'))
R = 3 ** 27
MAX = (R - 1) // 2
PAGES = R // 729
STACK = 2000000

def encode(a):
    return a if a <= MAX else a - R

rng = random.Random(270729)
addresses = [0, 1, 364, 365, 728, 729, 730, 6560, 65536, 1 << 32,
             MAX - 1, MAX, -MAX, -MAX + 1, -730, -729, -728, -1]
deltas = [-MAX, -729, -1, 0, 1, 728, 729, MAX]
pfns = [-1, 0, 1, PAGES // 2, PAGES // 2 + 1, PAGES - 1, PAGES]
cases = [(a, d, pfns[(i * len(deltas) + j) % len(pfns)])
         for i, a in enumerate(addresses) for j, d in enumerate(deltas)]
cases += [(rng.randint(-MAX, MAX), rng.randint(-MAX, MAX), rng.randrange(PAGES))
          for _ in range(2048)]

with tempfile.TemporaryDirectory(prefix='k3-native-port-') as directory:
    scratch = Path(directory)
    source, assembly, image = (scratch / name for name in ('probe.c', 'probe.s', 'probe.k3b'))
    source.write_text('''#include <k3/page.h>
#include "''' + str(ROOT / 'linux/native/lib/page.c') + '''"
k3_word host_number();
int main() {
    k3_word count=host_number();
    k3_word i;
    for (i=0; i<count; i++) {
        k3_addr address=host_number();
        k3_sword delta=host_number();
        k3_word pfn=host_number();
        k3_addr output=12345;
        print(k3t_addr_to_pfn(address));
        print(k3t_page_offset(address));
        print(k3t_pfn_to_addr(pfn,&output)); print(output);
        output=12345;
        print(k3t_addr_add(address,delta,&output)); print(output);
        output=12345;
        print(k3t_page_align(address,&output)); print(output);
        print(k3t_words_to_pages(delta)); print(k3t_get_order(delta));
    }
    print(__K3_C_ABI_VERSION__); print(sizeof(int));
    return 0;
}
''')
    subprocess.run([sys.executable, str(ROOT / 'tools/k3native.py'), str(source),
                    '--compiler', CC, '--stack', str(STACK), '-o', str(assembly)], check=True, timeout=30)
    with assembly.open('a') as stream:
        stream.write('\nfn_host_number:\n    trap #5\n    ret\n')
    subprocess.run([ASM, '--base', '1000000', str(assembly), '-o', str(image)], check=True, timeout=20)
    data = str(len(cases)) + '\n' + ''.join(f'{a} {d} {p}\n' for a, d, p in cases)
    result = subprocess.run([VM, '--stack', str(STACK), '-q', '-d', '-s', '50000000', str(image)],
                            input=data, capture_output=True, text=True, check=False, timeout=45)
    assert result.returncode == 0, (result.returncode, result.stdout[-2000:], result.stderr)
    actual = [int(line) for line in result.stdout.splitlines() if re.fullmatch(r'-?\d+', line)]
    expected = []
    for value, delta, pfn in cases:
        logical = value if value >= 0 else R + value
        pfn_valid = 0 <= pfn < PAGES
        added = logical + delta
        add_valid = 0 <= added < R
        aligned = (logical + 728) // 729 * 729
        align_valid = aligned < R
        needed = (delta + 728) // 729 if delta >= 0 else -1
        order = -1
        if delta > 0:
            order, capacity = 0, 1
            while capacity < needed:
                order += 1
                capacity *= 3
        expected += [logical // 729, logical % 729,
                     int(pfn_valid), encode(pfn * 729) if pfn_valid else 12345,
                     int(add_valid), encode(added) if add_valid else 12345,
                     int(align_valid), encode(aligned) if align_valid else 12345,
                     needed, order]
    expected += [1, 1]
    if actual != expected:
        for index, (got, want) in enumerate(zip(actual, expected)):
            assert got == want, (index, cases[index // 10] if index // 10 < len(cases) else 'metadata', got, want)
        raise AssertionError(('output length', len(actual), len(expected)))
    assert f'r7 = {STACK}\n' in result.stdout, result.stdout[-300:]
    # Zero-fill storage for T27X service tables is larger than the
    # initializer pool. Check the actual relocatable object's section.
    import json
    table = scratch / 'table.c'
    table.write_text('struct record { long cells[729]; }; struct record table[18];\n')
    obj = scratch / 'table.k3o'
    subprocess.run([sys.executable, str(ROOT / 'tools/k3native.py'), str(table),
                    '--compiler', CC, '--sections', '--library', '--link-symbols',
                    '-o', str(assembly)], check=True, timeout=20)
    subprocess.run([ASM, '-r', str(assembly), '-o', str(obj)], check=True, timeout=20)
    record = json.loads(obj.read_text())
    assert record['sections'][-1] == dict(name='.bss', offset=0, size=729 * 18)
    assert record['words'] == [0] * (729 * 18)

    # Failed frontend/preprocessor stages preserve an existing output file.
    protected = scratch / 'protected.s'
    protected.write_text('preserved\n')
    missing = scratch / 'missing.c'
    missing.write_text('#include <k3/not-present.h>\nint main(){return 0;}\n')
    bad = subprocess.run([sys.executable, str(ROOT / 'tools/k3native.py'), str(missing),
                          '--compiler', CC, '-o', str(protected)], capture_output=True, timeout=20)
    assert bad.returncode != 0 and protected.read_text() == 'preserved\n'
    # Native unsigned long is supported now. A multiword type remains a real
    # rejection case, with the same output-preservation guarantee.
    missing.write_text('unsigned long long main(){return 0;}\n')
    bad = subprocess.run([sys.executable, str(ROOT / 'tools/k3native.py'), str(missing),
                          '--compiler', CC, '-o', str(protected)], capture_output=True, timeout=20)
    assert bad.returncode != 0 and protected.read_text() == 'preserved\n'
    missing.write_text('unsigned long all=7625597484986UL;int main(){return all+1UL;}\n')
    subprocess.run([sys.executable, str(ROOT / 'tools/k3native.py'), str(missing),
                    '--compiler', CC, '--stack', str(STACK), '-o', str(protected)], check=True, timeout=30)
    subprocess.run([ASM, '--base', '1000000', str(protected), '-o', str(image)], check=True, timeout=20)
    unsigned = subprocess.run([VM, '--stack', str(STACK), '-d', str(image)],
                              capture_output=True, text=True, check=False, timeout=20)
    assert unsigned.returncode == 0 and 'r0 = 0\n' in unsigned.stdout and f'r7 = {STACK}\n' in unsigned.stdout, unsigned.stdout
print(f'test_native_port: {len(cases)} T27 page/address vectors, {len(cases) * 10} value comparisons, 2 failure-preservation cases, native unsigned frontend case, 0 failures')
