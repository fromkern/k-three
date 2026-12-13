/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_SWITCH_COUNT_H
#define K3_SWITCH_COUNT_H
#include <asm/k3_math54.h>
#include <asm/irqflags.h>

#ifdef CONFIG_SMP
#error Native switch counters require remote CPU snapshot support
#endif

/* __schedule holds the runqueue lock with interrupts disabled. The
 * unsigned counter rolls over after 3^54 switches. */
static inline void k3_count_switch(__k3_u54 *count)
{
    const __k3_u54 one = { 1, 0 };
    if (!k3_u54_add(count, &one, count)) {
        count->low = 0;
        count->high = 0;
    }
}

static inline __k3_u54 k3_read_switches(const __k3_u54 *count)
{
    unsigned long flags = arch_local_irq_save();
    __k3_u54 snapshot = *count;
    arch_local_irq_restore(flags);
    return snapshot;
}
#endif
