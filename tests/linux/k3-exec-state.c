// SPDX-License-Identifier: GPL-2.0-only
#include <linux/sched.h>
#include <linux/sched/task.h>
#include <linux/ptrace.h>
#include <asm/k3_preempt.h>

static struct task_struct task;
static union thread_union storage;

int main(void)
{
    struct thread_info *saved = current_thread_info();
    struct thread_info binding = INIT_THREAD_INFO(task);
    struct k3_exception_frame frame = { { 1, -2, 3, -4, 5, -6, 7 }, 1 };
    struct pt_regs *regs = &frame.regs;

    task.stack = storage.stack;
    storage.thread_info = binding;
    k3_preempt_bind(&storage.thread_info);
    set_tsk_thread_flag(&task, TIF_SYSCALL_TRACE);
    set_tsk_thread_flag(&task, TIF_SIGPENDING);
    ptrace_disable(&task);
    if (test_tsk_thread_flag(&task, TIF_SYSCALL_TRACE) ||
        !test_tsk_thread_flag(&task, TIF_SIGPENDING))
        return 1;
    task.thread.ksp = (unsigned long)(storage.stack + THREAD_SIZE);
    task.thread.pc = ULONG_MAX;
    task.thread.krsp = 987654321;
    flush_thread();
    if (task.thread.regs)
        return 2;
    task.thread.regs = regs;
    set_tsk_thread_flag(&task, TIF_SYSCALL_TRACE);
    flush_thread();
    if (regs->r0 || regs->r1 || regs->r2 || regs->r3 || regs->r4 || regs->r5 || regs->r6)
        return 3;
    if (task.thread.regs != regs || !user_mode(regs) ||
        task.thread.ksp != (unsigned long)(storage.stack + THREAD_SIZE) ||
        task.thread.pc != ULONG_MAX || task.thread.krsp != 987654321 ||
        !test_tsk_thread_flag(&task, TIF_SYSCALL_TRACE))
        return 4;
    k3_preempt_bind(saved);
    return 42;
}
