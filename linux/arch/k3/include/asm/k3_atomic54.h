/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_ATOMIC54_H
#define K3_ATOMIC54_H
#ifdef CONFIG_SMP
#error K3 multiword atomics require one executor
#endif
#include <asm/k3_math54.h>
#include <asm/irqflags.h>

/* Native shared counters. All accesses require stable supervisor memory.
 * Local IRQ exclusion serializes both limbs. NMI observers are unsupported. */
typedef struct { __k3_s54 value; } k3_atomic54_t;

static inline __k3_s54 k3_atomic54_read(const k3_atomic54_t *cell)
{
    unsigned long state = arch_local_irq_save();
    __k3_s54 value = cell->value;
    arch_local_irq_restore(state);
    return value;
}
static inline void k3_atomic54_set(k3_atomic54_t *cell, __k3_s54 value)
{
    unsigned long state = arch_local_irq_save();
    cell->value = value;
    arch_local_irq_restore(state);
}
static inline _Bool k3_atomic54_try_cmpxchg(k3_atomic54_t *cell, __k3_s54 *expected,
                                            __k3_s54 desired)
{
    unsigned long state = arch_local_irq_save();
    _Bool equal = !k3_s54_compare(&cell->value, expected);
    if (equal)
        cell->value = desired;
    else
        *expected = cell->value;
    arch_local_irq_restore(state);
    return equal;
}
#endif
