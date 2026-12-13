/* SPDX-License-Identifier: GPL-2.0-only */
#include <asm/k3_switch_count.h>

int k3_switch_count_ops(void);
int k3_switch_count_ops(void)
{
    unsigned long flags = arch_local_irq_save();
    __k3_u54 count = { 7625597484986UL, 3 };
    k3_count_switch(&count);
    __k3_u54 first = k3_read_switches(&count);
    count.low = 7625597484986UL;
    count.high = 7625597484986UL;
    k3_count_switch(&count);
    __k3_u54 last = k3_read_switches(&count);
    int disabled = arch_irqs_disabled();
    arch_local_irq_restore(flags);
    if (!disabled || first.low || first.high != 4) return 1;
    if (last.low || last.high) return 2;
    return 0;
}
