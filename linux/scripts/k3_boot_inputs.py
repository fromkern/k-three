# SPDX-License-Identifier: EUPL-1.2
"""Ordered native inputs shared by the component probe and selected Linux link."""

PROVIDER_STAGES = (
    ('arch-primitives', 'arch/k3/lib', (
        'rcu_identity.o', 'prandom_binary.o', 'task_flags.o', 'random_math.o',
        'bitmap_native.o', 'find_native.o', 'alloc_math.o', 'wire_bits.o',
        'swab_native.o', 'size_native.o', 'pgtable_native.o', 'mmio.o',
        'page_linux.o', 'preempt.o', 'bitops.o', 'math.o', 'math54.o',
        'log_geometry.o', 'cputime.o', 'err_identity.o', 'kstrtox_native.o',
        'scale.o', 'cpu_masks.o', 'time54.o', 'time_wire.o', 'ktime.o',
        'div54.o', 'uaccess_linux.o', 'mm_context.o', 'irqflags.o', 'atomic_linux.o',
    )),
    ('linux-kstrtox', 'lib', ('kstrtox.o',)),
    ('arch-native-runtime', 'arch/k3/lib/native', (
        'control.o', 'atomic.o', 'page.o', 'string.o', 'uaccess.o',
    )),
    ('arch-entry-object', 'arch/k3/kernel', ('entry.o',)),
)
