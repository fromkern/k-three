/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/errno.h>
#include <asm/k3_signal_entry.h>
#include <asm/k3_sigset.h>
#include <asm/irqflags.h>

_Static_assert(sizeof(struct sigcontext) == 14);

int k3_signal_entry_ops(void);
int k3_signal_entry_ops(void)
{
    struct k3_exception_frame before = { 0 };
    struct k3_exception_frame after = { 0 };
    struct sigcontext context;
    sigset_t mask, restored;

    unsigned long sp = 123;
    if (k3_signal_user_sp(&sp) != -EFAULT || sp != 123) return 21;
    sigfillset(&mask);
    sigemptyset(&restored);
    if (k3_pack_sigcontext(&context, &before, 10, 20, &mask) != -EINVAL) return 1;
    before.saved_mode = 1;
    before.regs.r0 = -3812798742493;
    before.regs.r1 = 1;
    before.regs.r2 = -2;
    before.regs.r3 = 3;
    before.regs.r4 = -4;
    before.regs.r5 = 5;
    before.regs.r6 = 3812798742493;
    if (k3_pack_sigcontext(&context, &before, 7625597484986UL, -729, &mask)) return 2;
    if (context.regs[0] != before.regs.r0 || context.regs[6] != before.regs.r6 ||
        context.regs[7] != -729 || context.epc != 7625597484986UL ||
        context.mode != 1 || context.status || !sigequalsets(&mask, &context.oldmask)) return 3;
    if (k3_unpack_sigcontext(&after, &restored, &context) != -EINVAL) return 4;
    after.saved_mode = 1;
    context.mode = 0;
    if (k3_unpack_sigcontext(&after, &restored, &context) != -EINVAL) return 5;
    context.mode = 1;
    context.status = 1;
    if (k3_unpack_sigcontext(&after, &restored, &context) != -EINVAL) return 6;
    context.status = 0;
    for (int i = 0; i < 3; i++) {
        context.oldmask.sig[i] = 2;
        if (k3_unpack_sigcontext(&after, &restored, &context) != -EINVAL) return 7;
        context.oldmask.sig[i] = mask.sig[i];
    }
    context.oldmask.sig[2] = 59049;
    if (k3_unpack_sigcontext(&after, &restored, &context) != -EINVAL) return 8;
    if (after.regs.r0 || !sigisemptyset(&restored)) return 9;
    context.oldmask = mask;
    if (k3_unpack_sigcontext(&after, &restored, &context)) return 10;
    if (after.regs.r0 != before.regs.r0 || after.regs.r1 != 1 || after.regs.r2 != -2 ||
        after.regs.r3 != 3 || after.regs.r4 != -4 || after.regs.r5 != 5 ||
        after.regs.r6 != before.regs.r6 || !user_mode(&after.regs)) return 11;
    sigdelset(&mask, SIGKILL);
    sigdelset(&mask, SIGSTOP);
    if (!sigequalsets(&mask, &restored) || !sigismember(&restored, 64)) return 12;
    unsigned long flags = arch_local_irq_save();
    int saved = k3_save_user_sigcontext((struct sigcontext *)59049, &before, &mask);
    int loaded = k3_restore_user_sigcontext(&after, &restored, (struct sigcontext *)59049);
    arch_local_irq_restore(flags);
    if (saved != -EPERM || loaded != -EPERM) return 13;
    return 0;
}
