/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_FOLIO_UNLOCK_H
#define K3_FOLIO_UNLOCK_H
#include <asm/bitops.h>
#include <asm/barrier.h>
#include <asm/irqflags.h>

/* Linux permits toggling flags 0..6 under the folio lock. Sample the
 * waiters trit and publish one word under UP interrupt exclusion. */
static inline _Bool k3_folio_unlock_flags(unsigned long mask, volatile unsigned long *flags)
{
    if (mask >= 2187UL) __builtin_trap();
    unsigned long saved = arch_local_irq_save();
    unsigned long word = *flags;
    _Bool waiters = k3_test_flag_cell(7, &word);
    for (int i = 0; i < 7; ++i) {
        if (test_bit(i, &mask)) {
            unsigned long place = 1UL << i;
            word = k3_test_flag_cell(i, &word) ? word - place : word + place;
        }
    }
    barrier();
    *flags = word;
    arch_local_irq_restore(saved);
    return waiters;
}
#endif
