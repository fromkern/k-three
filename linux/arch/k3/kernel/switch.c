// SPDX-License-Identifier: EUPL-1.2
#include <linux/sched.h>
#include <linux/sched/task.h>
#include <asm/k3_preempt.h>
#include <asm/k3_switch.h>
#include <asm/switch_to.h>
#include <asm/irqflags.h>
#include <k3/control.h>

extern struct task_struct *k3_swap_context(struct thread_struct *out,
                                           struct thread_struct *in,
                                           struct task_struct *last);
extern void k3_bad_thread_return(void);

int k3_prepare_context(struct task_struct *task,
                       const struct kernel_clone_args *args,
                       void (*entry)(struct task_struct *))
{
    struct k3_first_frame *frame;
    unsigned long base = (unsigned long)task->stack;
    unsigned long top = base + THREAD_SIZE;

    if (args->tls || (args->fn && (args->stack || args->stack_size)))
        return -EOPNOTSUPP;
    if (!args->fn && (args->kthread || !task->mm || !current->mm ||
                      !current->thread.regs || !user_mode(current->thread.regs)))
        return -EOPNOTSUPP;
    if (!base || top <= base || task_thread_info(task)->task != task)
        return -EINVAL;

    frame = (struct k3_first_frame *)(top - sizeof(*frame));
    frame->fn = args->fn;
    frame->arg = args->fn_arg;
    frame->kthread = args->kthread;
    task->thread.ksp = (unsigned long)frame;
    task->thread.pc = (unsigned long)entry;
    task->thread.krsp = (unsigned long)k3_bad_thread_return;
    task->thread.mode = K3_MODE_KERNEL;
    task->thread.regs = NULL;
    if (!args->fn) {
        /* Copy the post-TRAP PC and the entire user register bank. The
         * parent's return register is updated only after kernel_clone. */
        frame->user = *(struct k3_user_frame *)current->thread.regs;
        frame->user.exception.regs.r0 = 0;
        if (args->stack)
            frame->user.sp = args->stack;
        task->thread.regs = &frame->user.exception.regs;
    }
    return 0;
}

struct task_struct *__switch_to(struct task_struct *prev, struct task_struct *next)
{
    unsigned long base = (unsigned long)next->stack;
    unsigned long sp = next->thread.ksp;

    /* The UP supervisor has a single hardware trap frame (control 31).
     * It cannot be transferred between tasks by changing software stacks. */
    if (!arch_irqs_disabled() || k3t_read(31) || prev != current ||
        prev == next || !base || task_thread_info(next)->task != next ||
        next->thread.mode != K3_MODE_KERNEL || sp < base ||
        sp - base <= sizeof(struct thread_info) || sp - base >= THREAD_SIZE)
        __builtin_trap();
    k3_preempt_bind(task_thread_info(next));
    return k3_swap_context(&prev->thread, &next->thread, prev);
}
