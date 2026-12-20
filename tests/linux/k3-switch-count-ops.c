/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/kernel_stat.h>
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
    struct kernel_cpustat stats = {};
    stats.cpustat[CPUTIME_USER] = first;
    stats.cpustat[CPUTIME_IDLE].low = 7625597484986UL;
    stats.cpustat[CPUTIME_IDLE].high = 17;
    __k3_u54 idle = kcpustat_field(&stats, CPUTIME_IDLE, 0);
    int disabled = arch_irqs_disabled();
    arch_local_irq_restore(flags);
    if (!disabled || first.low || first.high != 4) return 1;
    if (last.low || last.high) return 2;
    if (idle.low != 7625597484986UL || idle.high != 17) return 3;
    __k3_u54 user = kcpustat_field(&stats, CPUTIME_USER, 0);
    if (user.low || user.high != 4 || arch_local_save_flags() != flags) return 4;
    return 0;
}
