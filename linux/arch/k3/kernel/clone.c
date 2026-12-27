// SPDX-License-Identifier: EUPL-1.2
#include <linux/sched.h>
#include <linux/sched/task.h>
#include <linux/kernel.h>
#include <asm/k3_switch.h>
#include <asm/k3_context.h>

static void __noreturn k3_ret_from_fork(struct task_struct *prev)
{
    struct k3_first_frame *frame = (struct k3_first_frame *)current->thread.ksp;
    int result;

    schedule_tail(prev);
    if (!frame->fn)
        k3_enter_user();
    if (!frame->kthread) {
        frame->user = (struct k3_user_frame){ 0 };
        current->thread.regs = &frame->user.exception.regs;
    }
    result = frame->fn(frame->arg);
    if (frame->kthread)
        do_exit(result);
    if (result || !user_mode(current->thread.regs))
        panic("K3 kernel entry returned without a user image (result %d)", result);
    k3_enter_user();
}

int copy_thread(struct task_struct *task, const struct kernel_clone_args *args)
{
    int ret = k3_prepare_context(task, args, k3_ret_from_fork);

    if (ret || args->fn)
        return ret;
#ifdef CONFIG_K3_INITRAMFS
    if (task->mm != current->mm)
        return k3_copy_image(task->mm, current->mm);
    return 0;
#else
    return -EOPNOTSUPP;
#endif
}
