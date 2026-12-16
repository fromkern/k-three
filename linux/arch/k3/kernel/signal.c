/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * linux/arch/k3/kernel/signal.c
 *
 * Signal dispatch and user frame delivery for K-Three Linux.
 */

#ifdef __K3_NATIVE_T27__
#include <linux/errno.h>
#include <asm/k3_signal_entry.h>
#include <asm/k3_sigset.h>
#include <asm/irqflags.h>
#include <k3/uaccess.h>

/* Reject invalid trits before any generic bit operation can trap.
 * Right shift rounds a balanced cell to the nearest multiple of three.
 * A negative remainder therefore exposes a non-Boolean digit.
 */
static bool k3_valid_sigmask(const sigset_t *mask)
{
    for (int i = 0; i < _NSIG_WORDS; ++i) {
        int word = (int)mask->sig[i];
        int count = i == 2 ? 10 : 27;
        if (word < 0)
            return false;
        while (count--) {
            int next = word >> 1;
            if (word < (next << 1))
                return false;
            word = next;
        }
        if (word)
            return false;
    }
    return true;
}

int k3_pack_sigcontext(struct sigcontext *out, const struct k3_exception_frame *frame,
                       unsigned long pc, int sp, const sigset_t *mask)
{
    const struct pt_regs *regs = &frame->regs;
    if (!user_mode(regs) || !k3_valid_sigmask(mask))
        return -EINVAL;
    out->regs[0] = regs->r0;
    out->regs[1] = regs->r1;
    out->regs[2] = regs->r2;
    out->regs[3] = regs->r3;
    out->regs[4] = regs->r4;
    out->regs[5] = regs->r5;
    out->regs[6] = regs->r6;
    out->regs[7] = sp;
    out->epc = pc;
    /* No user-writable status flags. ERET restores saved IRQ state. */
    out->status = 0;
    out->mode = 1;
    out->oldmask = *mask;
    return 0;
}

int k3_unpack_sigcontext(struct k3_exception_frame *frame, sigset_t *mask,
                         const struct sigcontext *context)
{
    if (!user_mode(&frame->regs) || context->mode != 1 || context->status ||
        !k3_valid_sigmask(&context->oldmask))
        return -EINVAL;
    frame->regs.r0 = context->regs[0];
    frame->regs.r1 = context->regs[1];
    frame->regs.r2 = context->regs[2];
    frame->regs.r3 = context->regs[3];
    frame->regs.r4 = context->regs[4];
    frame->regs.r5 = context->regs[5];
    frame->regs.r6 = context->regs[6];
    *mask = context->oldmask;
    sigdelset(mask, SIGKILL);
    sigdelset(mask, SIGSTOP);
    return 0;
}

/* Supervisor control MMIO register numbers, not user-frame offsets. */
enum {
    K3_SIG_PC = 11,
    K3_SIG_ASID = 12,
    K3_SIG_MODE = 13,
    K3_SIG_CURRENT_ASID = 21,
    K3_SIG_SP = 27,
    K3_SIG_TRAP_VALID = 31
};

static int k3_user_trap_asid(void)
{
    if (!arch_irqs_disabled() ||
        !k3t_read(K3_SIG_TRAP_VALID) || k3t_read(K3_SIG_CURRENT_ASID) ||
        k3t_read(K3_SIG_MODE) != 1)
        return 0;
    /* SAVED_SP is writable only when this trap switched stacks. A
     * read alone can expose a stale SP from an earlier exception.
     */
    if (k3t_write(K3_SIG_SP, k3t_read(K3_SIG_SP)))
        return 0;
    return k3t_read(K3_SIG_ASID);
}

static int k3_signal_asid(const struct k3_exception_frame *frame)
{
    return user_mode(&frame->regs) ? k3_user_trap_asid() : 0;
}

int k3_signal_user_sp(unsigned long *sp)
{
    unsigned long flags = arch_local_irq_save();
    int err = -EFAULT;
    if (k3_user_trap_asid() > 0) {
        *sp = (unsigned long)k3t_read(K3_SIG_SP);
        err = 0;
    }
    arch_local_irq_restore(flags);
    return err;
}

int k3_save_user_sigcontext(struct sigcontext __user *dst,
                           const struct k3_exception_frame *frame, const sigset_t *mask)
{
    struct sigcontext context;
    int asid = k3_signal_asid(frame);
    if (asid <= 0)
        return -EPERM;
    int err = k3_pack_sigcontext(&context, frame, k3t_read(K3_SIG_PC),
                                 k3t_read(K3_SIG_SP), mask);
    if (err)
        return err;
    int left = k3t_copy_to_user(asid, (int)dst, (int)&context, sizeof(context));
    if (left < 0)
        __builtin_trap();
    return left ? -EFAULT : 0;
}

int k3_restore_user_sigcontext(struct k3_exception_frame *frame, sigset_t *mask,
                              const struct sigcontext __user *src)
{
    struct sigcontext context;
    struct k3_exception_frame staged;
    sigset_t restored;
    int asid = k3_signal_asid(frame);
    if (asid <= 0)
        return -EPERM;
    int left = k3t_copy_from_user((int)&context, asid, (int)src, sizeof(context));
    if (left < 0)
        __builtin_trap();
    if (left)
        return -EFAULT;
    staged.saved_mode = frame->saved_mode;
    int err = k3_unpack_sigcontext(&staged, &restored, &context);
    if (err)
        return err;

    /* Publish only after validating a private copy. Neither the ASID nor
     * saved mode or IRQ state comes from userspace. ERET retains user
     * translation permissions for the restored PC and stack.
     */
    int old_sp = k3t_read(K3_SIG_SP);
    if (k3t_write(K3_SIG_SP, context.regs[7]))
        return -EFAULT;
    if (k3t_write(K3_SIG_PC, (int)context.epc)) {
        if (k3t_write(K3_SIG_SP, old_sp))
            __builtin_trap();
        return -EFAULT;
    }
    frame->regs = staged.regs;
    *mask = restored;
    return 0;
}

#else
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "vm.h"
#include "arch/k3/include/asm/signal.h"
#include "arch/k3/include/asm/ptrace.h"

#define K3_MAX_TASKS        8

static struct sigaction s_task_signals[K3_MAX_TASKS][_NSIG];
static uint32_t s_pending_signals[K3_MAX_TASKS];

extern int k3_get_current_pid(void);
extern void k3_exit_current_task(k3_vm *vm, int exit_code);

void init_signals(void)
{
    memset(s_task_signals, 0, sizeof(s_task_signals));
    memset(s_pending_signals, 0, sizeof(s_pending_signals));
}

int k3_do_sigaction(int pid, int sig, const struct sigaction *act, struct sigaction *oldact)
{
    if (pid < 0 || pid >= K3_MAX_TASKS || sig <= 0 || sig >= _NSIG) {
        return -22; /* -EINVAL */
    }
    if (sig == SIGKILL || sig == SIGSTOP) {
        return -22; /* Cannot catch SIGKILL or SIGSTOP */
    }

    if (oldact != NULL) {
        *oldact = s_task_signals[pid][sig];
    }
    if (act != NULL) {
        s_task_signals[pid][sig] = *act;
    }
    return 0;
}

int k3_send_signal(k3_vm *vm, int pid, int sig)
{
    if (pid < 0 || pid >= K3_MAX_TASKS || sig <= 0 || sig >= _NSIG) {
        return -22; /* -EINVAL */
    }

    /* Record pending signal */
    s_pending_signals[pid] |= (1U << sig);

    /* Default action for SIGKILL / SIGTERM */
    if (s_task_signals[pid][sig].sa_handler == SIG_DFL) {
        if (sig == SIGKILL || sig == SIGTERM || sig == SIGSEGV) {
            k3_exit_current_task(vm, 128 + sig);
            return 0;
        }
    }
    return 0;
}

bool k3_has_pending_signal(int pid, int *out_sig)
{
    if (pid >= 0 && pid < K3_MAX_TASKS) {
        for (int s = 1; s < _NSIG; ++s) {
            if (s_pending_signals[pid] & (1U << s)) {
                s_pending_signals[pid] &= ~(1U << s);
                if (out_sig) *out_sig = s;
                return true;
            }
        }
    }
    return false;
}
#endif
