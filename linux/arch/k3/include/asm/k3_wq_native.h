/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_WQ_NATIVE_H
#define K3_WQ_NATIVE_H
#include <linux/cpumask.h>
#include <linux/workqueue.h>
#include <asm/k3_hash.h>
#include <asm/k3_sched_avg.h>
#include <asm/irqflags.h>

/* Mirror wqattrs_equal. Ignore unused mask trits and the outer CPU
 * mask when affinity is strict. Hashes never cross the kernel ABI. */
static inline unsigned long k3_wq_hash(const struct workqueue_attrs *attrs)
{
    unsigned long hash = k3_hash_word((unsigned long)attrs->nice);
    hash = k3_hash_word(hash + attrs->affn_strict);
    for (unsigned int i = 0; i < nr_cpumask_bits; i++)
        hash = k3_hash_word(hash + cpumask_test_cpu(i, attrs->__pod_cpumask));
    if (!attrs->affn_strict)
        for (unsigned int i = 0; i < nr_cpumask_bits; i++)
            hash = k3_hash_word(hash + cpumask_test_cpu(i, attrs->cpumask));
    return hash;
}


/* The scheduler tick can interrupt a worker on the same CPU. */
static inline void k3_wq_stat(__k3_u54 *stat, unsigned long delta)
{
    unsigned long flags = arch_local_irq_save();
    stat->low += delta;
    if (stat->low < delta)
        stat->high++;
    arch_local_irq_restore(flags);
}

static inline void k3_wq_stamp(__k3_u54 *stamp, const __k3_u54 *runtime)
{
    unsigned long flags = arch_local_irq_save();
    *stamp = *runtime;
    arch_local_irq_restore(flags);
}

static inline bool k3_wq_below_threshold(__k3_u54 now, __k3_u54 start, unsigned long usec)
{
    __k3_u54 delta = k3_rq_sub(now, start);
    k3_u54_div_word(&delta, 1000);
    return !delta.high && delta.low < usec;
}
#endif
