/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/sched.h>
#include <linux/vtime.h>
static int guarded_count(void)
{
    guard(preempt)();
    guard(preempt_notrace)();
    return preempt_count();
}
static struct task_struct subject;
static struct thread_info binding;
int k3_vtime_ops(void);
int k3_vtime_ops(void)
{
    struct thread_info *saved = current_thread_info();
    subject.stack = &binding;
    binding.task = &subject;
    k3_preempt_bind(&binding);
    k3_task_flags_set(&subject.flags, &PF_IDLE);
    k3_task_flags_set(&subject.flags, &PF_SUSPEND_TASK);
    if (guarded_count()!=2*PREEMPT_DISABLE_OFFSET || preempt_count()) return 3;
    vtime_account_guest_enter();
    if (!vtime_is_vcpu(&subject) || subject.flags.words[0] != 4 ||
        subject.flags.words[1] != 81) return 1;
    vtime_account_guest_exit();
    k3_preempt_bind(saved);
    if (vtime_is_vcpu(&subject) || subject.flags.words[0] != 3 ||
        subject.flags.words[1] != 81) return 2;
    return 0;
}
