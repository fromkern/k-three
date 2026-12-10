#!/usr/bin/env python3
"""Compare native K3 unsigned-32 helpers against Python integer arithmetic."""
from pathlib import Path
import os
import random
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
ASM = os.environ.get('K3ASM', str(ROOT / 'build/k3asm'))
VM = os.environ.get('K3VM', str(ROOT / 'build/k3vm'))
MASK = (1 << 32) - 1
STACK = 2000000
rng = random.Random(2732)
bounds = [0, 1, 2, 3, 32767, 32768, 65535, 65536, (1 << 31) - 1, 1 << 31, MASK]
pairs = [(a, b) for a in bounds for b in bounds]
pairs += [(rng.randrange(1 << 32), rng.randrange(1 << 32)) for _ in range(96)]
cases = []
for a, b in pairs:
    for op, want in [('and', a & b), ('or', a | b), ('xor', a ^ b),
                     ('add', (a + b) & MASK), ('sub', (a - b) & MASK),
                     ('mul', (a * b) & MASK), ('div', a // b if b else 0),
                     ('mod', a % b if b else a)]:
        cases.append((op, a, b, want))
values = bounds + [rng.randrange(1 << 32) for _ in range(96)]
for a in values:
    cases.append(('not', a, 0, (~a) & MASK))
    cases.append(('clz', a, 0, 32 - a.bit_length()))
    shifts = list(range(-1, 34)) if a in bounds else [rng.randrange(34)]
    for shift in shifts:
        cases.append(('shl', a, shift, (a << shift) & MASK if 0 <= shift < 32 else 0))
        cases.append(('shr', a, shift, a >> shift if 0 <= shift < 32 else 0))

subprocess.run(['python3', str(ROOT / 'tools/scripts/k3_gen_u32.py'), '--check'], check=True)
with tempfile.TemporaryDirectory(prefix='k3-u32-') as directory:
    scratch = Path(directory)
    shutil.copy2(ROOT / 'runtime/u32.s', scratch / 'u32.s')
    for start in range(0, len(cases), 128):
        batch = cases[start:start + 128]
        source = scratch / 'probe.s'
        image = scratch / 'probe.k3b'
        lines = [f'    li r7, #{STACK}']
        for op, a, b, _ in batch:
            lines += [f'    li r0, #{a}', f'    li r1, #{b}', f'    call __k3_u32_{op}',
                      '    trap #3', '    ldi r0, #10', '    trap #1']
        lines += ['    mov r0, r7', '    trap #3', '    ldi r0, #10', '    trap #1', '    halt',
                  '.include "u32.s"']
        source.write_text('\n'.join(lines) + '\n')
        assembled = subprocess.run([ASM, '--base', '1000000', str(source), '-o', str(image)],
                                   capture_output=True, text=True, timeout=20)
        assert assembled.returncode == 0, assembled.stderr
        result = subprocess.run([VM, '--stack', str(STACK), '-q', '-s', '5000000', str(image)],
                                capture_output=True, text=True, timeout=30)
        assert result.returncode == 0, (start, result.returncode, result.stdout, result.stderr)
        got = [int(line) for line in result.stdout.splitlines()]
        expected = [want for _, _, _, want in batch] + [STACK]
        if got != expected:
            for index, (actual, want) in enumerate(zip(got, expected)):
                assert actual == want, (start + index, batch[index] if index < len(batch) else 'stack', actual, want)
            raise AssertionError((start, 'output length', len(got), len(expected)))
print(f'test_u32_runtime: {len(cases)} native vectors across 12 operations, 0 failures')
