// SPDX-License-Identifier: EUPL-1.2
#include <linux/sched.h>
#include <linux/sched/debug.h>
#include <linux/sched/task_stack.h>
#include <asm/k3_stacktrace.h>

void show_stack(struct task_struct *task, unsigned long *sp, const char *loglvl)
{
    struct k3_stack_scan scan;
    unsigned long marker = 0, offset;
    void *stack;
    bool init;

    if (!task)
        task = current;
    stack = task ? try_get_task_stack(task) : NULL;
    if (!stack) {
        printk("%sStack unavailable\n", loglvl);
        return;
    }
    if (!sp)
        sp = task == current ? &marker : (unsigned long *)READ_ONCE(task->thread.ksp);
    if (!k3_stack_begin(&scan, stack, sp)) {
        printk("%sStack pointer outside task stack\n", loglvl);
    } else {
        printk("%sCall trace (possible return addresses)\n", loglvl);
        while (k3_stack_next(&scan, &init, &offset))
            printk("%s ? %s+%lu\n", loglvl, init ? "_sinittext" : "_stext", offset);
    }
    put_task_stack(task);
}
