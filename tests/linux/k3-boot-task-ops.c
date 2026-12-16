/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/sched.h>
#include <asm/k3_boot_task.h>
#include <asm/irqflags.h>
#include <asm/k3_jobctl.h>
#include <asm/k3_exec_id.h>
#include <asm/k3_sigchld.h>
#include <linux/syscalls.h>
#include <linux/errno.h>
#include <linux/mm_types.h>
#include <asm/mmu_context.h>
#include <asm/k3_wait.h>

static long retry(struct restart_block *block)
{
    if (block != &current->restart_block)
        return -EINVAL;
    block->fn = do_no_restart_syscall;
    return ++block->arch_data;
}

static struct task_struct subject;
static struct mm_struct borrowed;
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

    subject.restart_block.fn = do_no_restart_syscall;
    if (sys_restart_syscall() != -EINTR)
        result = 6;
    subject.restart_block.arch_data = 41;
    subject.restart_block.fn = retry;
    if (sys_restart_syscall() != 42 || subject.restart_block.arch_data != 42 ||
        sys_restart_syscall() != -EINTR)
        result = 7;

    struct k3_jobctl stop = { 0 };
    struct k3_task_flags mask = JOBCTL_STOP_PENDING;
    k3_task_flags_set(&mask, &JOBCTL_STOP_CONSUME);
    if (!k3_jobctl_valid(&mask, true) || k3_jobctl_valid(&mask, false) ||
        k3_jobctl_valid(&JOBCTL_TRAPPING, true) || k3_jobctl_valid(&JOBCTL_TRACED, true))
        result = 8;
    k3_jobctl_record(&stop, &mask, SIGSTOP);
    k3_jobctl_record(&stop, &JOBCTL_TRAP_STOP, 0);
    k3_task_flags_set(&stop.flags, &JOBCTL_TRACED);
    k3_task_flags_set(&stop.flags, &JOBCTL_STOP_DEQUEUED);
    if (k3_jobctl_clear_pending(&stop, &JOBCTL_STOP_PENDING) ||
        !k3_jobctl_clear_pending(&stop, &JOBCTL_TRAP_STOP) ||
        stop.flags.words[0] || !k3_task_flags_test(&stop.flags, &JOBCTL_TRACED) ||
        stop.stop_signal != SIGSTOP)
        result = 9;

    __k3_u54 parent = { ULONG_MAX, 10 }, child;
    k3_exec_inherit(&child, &parent);
    if (k3_exec_changed(&child, &parent))
        result = 10;
    k3_exec_advance(&parent);
    if (!k3_exec_changed(&child, &parent) || parent.low || parent.high != 11 ||
        !arch_irqs_disabled())
        result = 11;
    __k3_u54 ns = { ULONG_MAX, ULONG_MAX }, extra = { 10000001, 0 };
    if (k3_sigchld_ticks(ns, &extra) != 1 || k3_sigchld_ticks(extra, NULL) != 1)
        result = 12;

    int allowed = WNOHANG | WUNTRACED | WCONTINUED | __WNOTHREAD | __WALL | __WCLONE;
    if (!k3_wait_options_valid(allowed, allowed) || WSTOPPED != WUNTRACED ||
        k3_wait_options_valid(WEXITED, allowed) || k3_wait_options_valid(WNOWAIT, allowed) ||
        k3_wait_options_valid(-1, allowed) || k3_wait_options_valid(__WALL * 2, allowed) ||
        k3_wait_options_valid(__WCLONE * 3, allowed))
        result = 13;
    if (k3_wait_exit_code(-1) != 65280 || k3_wait_exit_code(257) != 256 ||
        k3_wait_exit_code(-256) || k3_wait_exit_code(-3812798742493) != 8960)
        result = 14;
    k3_uaccess_set_asid(1);
    if (!access_ok(&subject, 1))
        result = 15;
    enter_lazy_tlb(&borrowed, &subject);
    if (access_ok(&subject, 1) || !arch_irqs_disabled())
        result = 16;
    k3_preempt_bind(saved);
    arch_local_irq_restore(irq);
    return result;
}
