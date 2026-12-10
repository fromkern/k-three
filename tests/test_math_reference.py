#!/usr/bin/env python3
"""Compare C arithmetic with integer modular arithmetic, including 54-trit products."""
import os
import random
import subprocess

radix = 3 ** 27
maximum = (radix - 1) // 2
rng = random.Random(2709)
bounds = [-maximum, -maximum + 1, -9842, -1, 0, 1, 9842, maximum - 1, maximum]
cases = [(a, b, k) for a in bounds for b in bounds for k in (0, 1, 26, 27, 28)]
cases += [(rng.randint(-maximum, maximum), rng.randint(-maximum, maximum),
           rng.randrange(29)) for _ in range(2048)]
probe = os.environ.get('K3MATH', 'build/math_probe')
result = subprocess.run([probe], input=''.join(f'{a} {b} {k}\n' for a, b, k in cases),
                        text=True, capture_output=True, timeout=60, check=True)
rows = result.stdout.splitlines()
assert len(rows) == len(cases), (len(rows), len(cases), result.stderr)
checks = 0

def wrap(value):
    return (value + maximum) % radix - maximum

for (a, b, shift), row in zip(cases, rows):
    expected = []
    for exact in (a + b, a - b):
        low = wrap(exact)
        carry = (exact - low) // radix
        expected += [int(carry != 0), low, carry]
    exact = a * b
    low = wrap(exact)
    high = (exact - low) // radix
    expected += [int(high != 0), low, high]
    exact = a * 3 ** shift
    expected += [int(exact < -maximum or exact > maximum), wrap(exact)]
    divisor = 3 ** shift
    expected += [(a + divisor // 2) // divisor]
    actual = list(map(int, row.split()))
    assert actual == expected, ((a, b, shift), actual, expected)
    checks += len(expected)
print(f'test_math_reference: {len(cases)} vectors, {checks} comparisons, 0 failures')
