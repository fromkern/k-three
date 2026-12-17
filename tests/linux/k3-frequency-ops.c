/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/cpufreq.h>
#include <linux/trace_events.h>
int k3_frequency_ops(void);
int k3_frequency_ops(void)
{
    _Static_assert(sizeof(struct trace_seq)==8192, "trace record size");
    _Static_assert(sizeof(struct ring_buffer_event)==4, "trace header octets");
    if (PM_QOS_LATENCY_ANY_NS != 2147483647000L || sizeof(pm_qos_value_t)!=1)
        return 1;
    if (cpufreq_scale(100, 3, 2)!=66 ||
        cpufreq_scale(ULONG_MAX, ULONG_MAX, ULONG_MAX)!=ULONG_MAX ||
        cpufreq_scale(ULONG_MAX, 1, 2)!=ULONG_MAX-1)
        return 2;
    unsigned long saved = arch_local_irq_save();
    if (arch_local_save_flags() || !arch_irqs_disabled())
        return 3;
    arch_local_irq_enable();
    if (arch_local_save_flags()!=1 || arch_irqs_disabled())
        return 4;
    arch_local_irq_restore(saved);
    return 0;
}
