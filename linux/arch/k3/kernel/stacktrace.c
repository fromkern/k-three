// SPDX-License-Identifier: EUPL-1.2
#include <linux/sched.h>
#include <linux/sched/debug.h>
#include <linux/sched/task_stack.h>
#include <asm/k3_stacktrace.h>

void show_stack(struct task_struct *task, unsigned long *sp, const char *loglvl)
{
    struct k3_stack_scan scan;
    unsigned long offset;
    void *stack;
    bool init;

    if (!task)
        task = current;
    stack = task ? try_get_task_stack(task) : NULL;
    if (!stack) {
        printk("%sStack unavailable\n", loglvl);
        return;
    }
    if (sp) {
        if (!k3_stack_begin(&scan, stack, sp)) {
            printk("%sStack pointer outside task stack\n", loglvl);
        } else {
            printk("%sCall trace (possible return addresses)\n", loglvl);
            while (k3_stack_next(&scan, &init, &offset))
                printk("%s ? %s+%lu\n", loglvl, init ? "_sinittext" : "_stext", offset);
        }
    } else {
        unsigned long pc;

        if (task == current) {
            pc = (unsigned long)__builtin_return_address(0);
            sp = __builtin_frame_address(0);
        } else {
            pc = READ_ONCE(task->thread.pc);
            sp = (unsigned long *)READ_ONCE(task->k3_wait_frame);
        }
        printk("%sCall trace\n", loglvl);
        if (k3_text_offset(pc, &init, &offset))
            printk("%s %s+%lu\n", loglvl, init ? "_sinittext" : "_stext", offset);
        if (k3_stack_begin(&scan, stack, sp))
            while (k3_frame_next(&scan, &init, &offset))
                printk("%s %s+%lu\n", loglvl, init ? "_sinittext" : "_stext", offset);
        else
            printk("%sNo saved frame chain\n", loglvl);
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
