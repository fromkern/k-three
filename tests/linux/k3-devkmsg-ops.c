/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/string.h>
#include <asm/k3_devkmsg.h>
#include "../../../kernel/printk/printk_ringbuffer.h"

int k3_devkmsg_ops(void);
int k3_devkmsg_ops(void)
{
    k3_atomic54_t cell;
    __k3_u54 middle = { 3812798742494UL, 7625597484986UL };
    __k3_u54 full = { 7625597484986UL, 7625597484986UL };
    __k3_u54 none = { 0, 0 };
    unsigned long state = arch_local_irq_save();
    k3_devkmsg_set(&cell, middle);
    __k3_u54 seq = k3_devkmsg_read(&cell);
    int disabled = arch_irqs_disabled();
    arch_local_irq_restore(state);
    if (!disabled || !prb_seq_eq(seq, middle))
        return 1;
    if (arch_irqs_disabled() != arch_irqs_disabled_flags(state))
        return 2;
    k3_devkmsg_set(&cell, full);
    seq = k3_devkmsg_read(&cell);
    if (!prb_seq_eq(seq, full) || !prb_seq_zero(prb_seq_add(seq, 1)))
        return 3;
    if (k3_devkmsg_lost(none, full) != 1 || k3_devkmsg_lost(full, full))
        return 4;
    __k3_u54 next = { 0, 1 };
    if (k3_devkmsg_lost(next, none) != 7625597484986UL)
        return 5;
    __k3_u54 prev = { 7625597484985UL, 0 };
    if (k3_devkmsg_lost(next, prev) != 2)
        return 6;
    if (arch_irqs_disabled() != arch_irqs_disabled_flags(state))
        return 7;
    return 0;
}
