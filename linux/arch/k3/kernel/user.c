// SPDX-License-Identifier: EUPL-1.2
#include <linux/sched.h>
#include <linux/sched/task.h>
#include <linux/mm_types.h>
#include <linux/resume_user_mode.h>
#include <asm/irqflags.h>
#include <asm/k3_context.h>
#include <asm/k3_nofault.h>
#include <asm/k3_user.h>

typedef void (*k3_trap_handler)(struct k3_user_frame *frame, unsigned long asid,
                                int reason, int code);
extern void __noreturn k3_restore_user(struct k3_user_frame *frame,
                                       unsigned long asid, k3_trap_handler handler);

/* The exec loader has committed the mm and copied both terminated vectors
 * and their strings to the new ASID. Never expose stale supervisor GPRs. */
void k3_start_thread(unsigned long entry, unsigned long sp, int argc,
                     unsigned long argv, unsigned long envp)
{
    struct k3_user_frame *frame = (struct k3_user_frame *)current->thread.regs;

    if (!frame || !current->mm || argc < 0)
        __builtin_trap();
    *frame = (struct k3_user_frame){ 0 };
    frame->exception.saved_mode = K3_MODE_USER;
    frame->exception.regs.r0 = argc;
    frame->exception.regs.r1 = argv;
    frame->exception.regs.r2 = envp;
    frame->pc = entry;
    frame->sp = sp;
}

/* ERET has consumed the single hardware context. The kernel owns this
 * task's register frame, so ordinary Linux syscalls can sleep, run with
 * IRQs enabled and use the supervisor uaccess alias. */
static void __noreturn k3_user_trap(struct k3_user_frame *frame, unsigned long asid,
                                    int reason, int code)
{
    struct pt_regs *regs = &frame->exception.regs;

    if (regs != current->thread.regs || !user_mode(regs) ||
        !current->mm || current->mm->context.root.asid != asid ||
        !asid || asid != k3_bound_user_asid() || arch_irqs_disabled() ||
        k3t_read(31) || k3t_read(21))
        __builtin_trap();

    if (reason != 5) {
        pr_err("K3 user fault %d at %lu (pid %d)\n", reason, frame->pc, current->pid);
        do_exit(reason == 2 ? SIGSEGV : SIGILL);
    }
    regs->r0 = code ? -ENOSYS : k3_dispatch_linux_syscall(regs);
    k3_enter_user();
}

void __noreturn k3_enter_user(void)
{
    struct k3_user_frame *frame = (struct k3_user_frame *)current->thread.regs;

    if (!frame || !user_mode(&frame->exception.regs) || !current->mm ||
        arch_irqs_disabled() || k3t_read(31) || k3t_read(21))
        __builtin_trap();

    while (need_resched() || test_thread_flag(TIF_NOTIFY_RESUME)) {
        if (need_resched())
            schedule();
        if (test_thread_flag(TIF_NOTIFY_RESUME))
            resume_user_mode_work(&frame->exception.regs);
    }
    k3_mm_bind(&current->mm->context);
    k3_restore_user(frame, current->mm->context.root.asid, k3_user_trap);
}
