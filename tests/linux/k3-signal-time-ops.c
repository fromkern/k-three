/* SPDX-License-Identifier: EUPL-1.2 */
#include <asm/k3_signal_time.h>
#include <asm/resource.h>
#include <asm/delay.h>

_Static_assert(RLIM_NLIMITS == 16 && RLIMIT_RTTIME == 15);
_Static_assert(RLIM_INFINITY == 7625597484986UL);

int k3_signal_time_ops(void);
int k3_signal_time_ops(void)
{
    __delay(3);
    struct task_cputime_atomic sample = INIT_CPUTIME_ATOMIC;
    __k3_u54 one = { 1, 0 };
    __k3_u54 most = { 7625597484986UL, 7625597484986UL };
    __k3_u54 half = { 3812798742493UL, 3812798742493UL };
    __k3_u54 almost = { 7625597484986UL, 3 };
    __k3_u54 value = k3_cputime_read(&sample.utime);
    if (value.low || value.high) return 1;
    unsigned long irq = arch_local_irq_save();
    k3_cputime_add(&sample.utime, almost);
    k3_cputime_add(&sample.utime, one);
    value = k3_cputime_read(&sample.utime);
    int disabled = arch_irqs_disabled();
    arch_local_irq_restore(irq);
    if (!disabled || value.low || value.high != 4) return 2;
    k3_cputime_add(&sample.stime, half);
    k3_cputime_add(&sample.stime, one);
    value = k3_cputime_read(&sample.stime);
    if (value.low != half.low + 1 || value.high != half.high) return 3;
    k3_cputime_add(&sample.sum_exec_runtime, most);
    value = k3_cputime_read(&sample.sum_exec_runtime);
    if (value.low != most.low || value.high != most.high) return 4;
    k3_cputime_add(&sample.sum_exec_runtime, one);
    value = k3_cputime_read(&sample.sum_exec_runtime);
    if (value.low || value.high) return 5;
    value = k3_cputime_read(&sample.utime);
    if (value.low || value.high != 4) return 6;
    return arch_irqs_disabled() != arch_irqs_disabled_flags(irq);
}
