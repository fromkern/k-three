// SPDX-License-Identifier: GPL-2.0-only
#include <linux/irq_work.h>
#include <asm/k3_task_flags.h>

/* upstream claim */

static struct irq_work item;

int main(void)
{
	struct irq_work *work = &item;
	int flags;
	int tags = IRQ_WORK_HARD_IRQ + IRQ_WORK_LAZY + CSD_TYPE_IRQ_WORK;

	atomic_set(&work->node.a_flags, IRQ_WORK_HARD_IRQ + IRQ_WORK_LAZY);
	if (!irq_work_claim(work) || irq_work_claim(work))
		return -1;
	if (atomic_read(&work->node.a_flags) != tags + IRQ_WORK_BUSY + IRQ_WORK_PENDING)
		return -2;

	/* upstream release pending */
	if (flags != tags + IRQ_WORK_BUSY || !irq_work_claim(work))
		return -3;
	/* A requeue must survive the old callback's completion. */
	/* upstream complete */
	if (atomic_read(&work->node.a_flags) != tags + IRQ_WORK_BUSY + IRQ_WORK_PENDING)
		return -4;
	/* upstream release pending */
	/* upstream complete */
	if (atomic_read(&work->node.a_flags) != tags)
		return -5;
	return 42;
}
