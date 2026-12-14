/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_IRQD_H
#define K3_IRQD_H

#include <asm/irqflags.h>
#include <asm/k3_task_flags.h>

/* The UP descriptor lock serializes chip operations. Publish trigger changes
 * in one cell, with no window where only part of the trigger is visible. */
static inline void k3_irq_flags_update(unsigned int *word, unsigned int clear,
                                       unsigned int set)
{
    unsigned long saved = arch_local_irq_save();
    unsigned int old = *word;
    unsigned int next = clear ? k3_flags_word_clear(old, clear) : old;
    *word = next | set;
    arch_local_irq_restore(saved);
}
#endif
