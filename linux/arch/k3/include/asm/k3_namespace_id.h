/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_NAMESPACE_ID_H
#define K3_NAMESPACE_ID_H
#include <linux/types.h>
#include <asm/irqflags.h>
#ifdef CONFIG_SMP
#error Native namespace allocation requires cross-CPU serialization
#endif

/* A single namespace counter is shared by every namespace type. The
 * reference CPU has no NMI. Masking IRQs covers both limbs and prevents
 * nested writers, so there is no per-CPU batch or reverse counter.
 * The ID is immutable from insertion until the RCU grace period ends. */
static inline __k3_u54 k3_next_namespace_id(__k3_u54 *last)
{
    unsigned long flags = arch_local_irq_save();
    if (++last->low == 0 && ++last->high == 0)
        __builtin_trap();
    __k3_u54 result = *last;
    arch_local_irq_restore(flags);
    return result;
}

static inline int k3_namespace_order(__k3_u54 a, __k3_u54 b)
{
    if (a.high != b.high)
        return a.high < b.high ? -1 : 1;
    return (a.low > b.low) - (a.low < b.low);
}
#endif
