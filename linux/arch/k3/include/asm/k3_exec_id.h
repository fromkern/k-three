/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_EXEC_ID_H
#define K3_EXEC_ID_H
#include <linux/types.h>
#include <asm/irqflags.h>
#ifdef CONFIG_SMP
#error K3 exec generation snapshots require an SMP synchronization protocol
#endif

/* Single executor, no sleeping between accesses. Never expose the two
 * limbs on opposite sides of a carry to the SIGCHLD domain check. */
static inline void k3_exec_advance(__k3_u54 *id)
{
    unsigned long irq = arch_local_irq_save();
    if (++id->low == 0)
        ++id->high;
    arch_local_irq_restore(irq);
}

static inline void k3_exec_inherit(__k3_u54 *child, const __k3_u54 *parent)
{
    unsigned long irq = arch_local_irq_save();
    child->low = parent->low;
    child->high = parent->high;
    arch_local_irq_restore(irq);
}

static inline bool k3_exec_changed(const __k3_u54 *inherited, const __k3_u54 *parent)
{
    unsigned long irq = arch_local_irq_save();
    bool changed = inherited->low != parent->low || inherited->high != parent->high;
    arch_local_irq_restore(irq);
    return changed;
}
#endif
