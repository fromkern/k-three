// SPDX-License-Identifier: EUPL-1.2
#include "../../../kernel/sched/sched.h"

int k3_rq_lock_ops(void);
int k3_rq_lock_ops(void)
{
    struct rq_flags rf;
    struct rq *rq = this_rq();
    int before = preempt_count();
    unsigned long saved = arch_local_irq_save();

    if (rq != cpu_rq(0))
        return 1;
    rq_lock_irqsave(rq, &rf);
    if (!arch_irqs_disabled() || preempt_count() != before + PREEMPT_LOCK_OFFSET)
        return 2;
    rq_unlock_irqrestore(rq, &rf);
    if (!arch_irqs_disabled() || preempt_count() != before)
        return 3;
    arch_local_irq_enable();
    if (this_rq_lock_irq(&rf) != rq || !arch_irqs_disabled())
        return 4;
    rq_unlock_irq(rq, &rf);
    if (arch_irqs_disabled() || preempt_count() != before)
        return 5;
    if (!raw_spin_rq_trylock(rq))
        return 6;
    raw_spin_rq_unlock(rq);
    if (preempt_count() != before)
        return 7;
    arch_local_irq_restore(saved);
    return 0;
}

int main(void);
int main(void)
{
    int err = k3_rq_lock_ops();
    return err ? -err : 42;
}
