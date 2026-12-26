// SPDX-License-Identifier: GPL-2.0-only
#include <linux/sched.h>
#include <linux/sched/task.h>
#include <asm/irqflags.h>
#include <asm/k3_switch.h>
#include <asm/k3_preempt.h>
#include <asm/switch_to.h>

union thread_union k3_primary;
static union thread_union secondary;
static struct task_struct parent;
static struct task_struct child;
static int visits;
static int error;

static int count(void *arg)
{
    if (arg != &visits || current != &child || preempt_count() != 2 ||
        !arch_irqs_disabled())
        return -1;
    visits++;
    return visits;
}

static void child_entry(struct task_struct *prev)
{
    volatile unsigned long sentinel = 3812798742494UL;
    struct k3_first_frame *frame = (struct k3_first_frame *)child.thread.ksp;
    for (int round = 1; round <= 4; round++) {
        if (prev != &parent || !frame->kthread || frame->fn(frame->arg) != round ||
            sentinel != 3812798742494UL)
            error = round;
        switch_to(&child, &parent, prev);
    }
    __builtin_trap();
}

int main(void)
{
    struct thread_info *saved = current_thread_info();
    unsigned long irq = arch_local_irq_save();
    volatile int sentinel = 12345;
    struct kernel_clone_args args = { .fn_arg = &visits, .kthread = true };
    struct task_struct *last;

    parent.stack = k3_primary.stack;
    child.stack = secondary.stack;
    k3_primary.thread_info.task = &parent;
    k3_primary.thread_info.preempt_count = 1;
    secondary.thread_info.task = &child;
    secondary.thread_info.preempt_count = 2;
    child.thread.ksp = 17;
    if (k3_prepare_context(&child, &args, child_entry) != -EOPNOTSUPP ||
        child.thread.ksp != 17)
        return 1;
    args.fn = count;
    args.tls = 1;
    if (k3_prepare_context(&child, &args, child_entry) != -EOPNOTSUPP)
        return 2;
    args.tls = 0;
    if (k3_prepare_context(&child, &args, child_entry))
        return 3;
    k3_preempt_bind(&k3_primary.thread_info);
    for (int round = 1; round <= 4; round++) {
        switch_to(&parent, &child, last);
        if (last != &child || current != &parent || !arch_irqs_disabled() ||
            preempt_count() != 1 || sentinel != 12345 || visits != round || error)
            return 4;
        if (child.thread.ksp <= (unsigned long)child.stack ||
            child.thread.ksp >= (unsigned long)child.stack + THREAD_SIZE ||
            child.thread.pc != child.thread.krsp)
            return 5;
    }
    k3_preempt_bind(saved);
    arch_local_irq_restore(irq);
    return 42;
}
