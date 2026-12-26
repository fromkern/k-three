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

void show_regs(struct pt_regs *regs)
{
    show_regs_print_info(KERN_DEFAULT);
    /* Trap entry saves r6 down to r0 in this prefix. The hardware PC and
     * user SP are live control state, not part of the supplied snapshot. */
    printk(KERN_DEFAULT "r0 %d r1 %d r2 %d r3 %d\n",
           regs->r0, regs->r1, regs->r2, regs->r3);
    printk(KERN_DEFAULT "r4 %d r5 %d r6 %d\n",
           regs->r4, regs->r5, regs->r6);
}
