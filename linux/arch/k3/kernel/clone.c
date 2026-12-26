// SPDX-License-Identifier: EUPL-1.2
#include <linux/sched.h>
#include <linux/sched/task.h>
#include <linux/kernel.h>
#include <asm/k3_switch.h>

static void __noreturn k3_ret_from_fork(struct task_struct *prev)
{
    struct k3_first_frame *frame = (struct k3_first_frame *)current->thread.ksp;
    int result;

    schedule_tail(prev);
    result = frame->fn(frame->arg);
    if (frame->kthread)
        do_exit(result);
    /* A successful kernel_init must continue through a real user frame. */
    panic("K3 user return from kernel entry is unsupported (result %d)", result);
}

int copy_thread(struct task_struct *task, const struct kernel_clone_args *args)
{
    return k3_prepare_context(task, args, k3_ret_from_fork);
}
