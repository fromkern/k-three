/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/sched.h>
#include <asm/k3_boot_task.h>
#include <asm/irqflags.h>

static struct task_struct subject;
static union thread_union storage;

int k3_boot_task_ops(void);
int k3_boot_task_ops(void)
{
    struct thread_info initial = INIT_THREAD_INFO(subject);
    struct thread_struct kernel = INIT_THREAD;
    struct thread_info *saved = current_thread_info();
    unsigned long irq = arch_local_irq_save();

    storage.thread_info = initial;
    subject.stack = storage.stack;
    subject.thread = kernel;
    k3_boot_bind_task(&subject, &storage.thread_info);
    int result = 0;
    if (current != &subject || task_thread_info(current) != current_thread_info())
        result = 1;
    if (preempt_count() != INIT_PREEMPT_COUNT || !arch_irqs_disabled())
        result = 2;
    if (subject.thread.ksp != (unsigned long)(storage.stack + THREAD_SIZE))
        result = 3;
    set_preempt_need_resched();
    if (!test_tsk_need_resched(&subject))
        result = 4;
    clear_tsk_need_resched(&subject);
    if (test_preempt_need_resched())
        result = 5;

    k3_preempt_bind(saved);
    arch_local_irq_restore(irq);
    return result;
}
