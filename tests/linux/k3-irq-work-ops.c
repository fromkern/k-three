/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/irq_work.h>

static int callbacks;
static void observe(struct irq_work *work)
{
    if (irq_work_is_hard(work))
        callbacks++;
}
static struct irq_work hard = IRQ_WORK_INIT_HARD(observe);

int k3_irq_work_ops(void);
int k3_irq_work_ops(void)
{
    struct irq_work normal;
    init_irq_work(&normal, observe);
    if (normal.node.llist.next || normal.irqwait.task ||
        irq_work_is_hard(&normal) || irq_work_is_busy(&normal))
        return 1;
    if (hard.node.u_flags != IRQ_WORK_HARD_IRQ || !irq_work_is_hard(&hard))
        return 2;
    atomic_set(&normal.node.a_flags, IRQ_WORK_CLAIMED);
    if (!irq_work_is_pending(&normal) || !irq_work_is_busy(&normal))
        return 3;
    if (normal.node.u_flags != IRQ_WORK_CLAIMED)
        return 4;
    normal.func(&normal);
    hard.func(&hard);
    return callbacks == 1 ? 0 : 5;
}
