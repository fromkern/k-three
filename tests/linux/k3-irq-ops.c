/* SPDX-License-Identifier: EUPL-1.2 */
#include <asm/irq.h>
#include <asm/irqflags.h>
#include <asm/ptrace.h>

static volatile int events;
static volatile int failure;

static void observe_irq(struct pt_regs *regs)
{
    if (!regs || user_mode(regs) || !arch_irqs_disabled())
        failure = 1;
    if (k3_irq_active_line() != K3_IRQ_TIMER || k3_irq_pending())
        failure = 2;
    events++;
}

int k3_irq_ops(void);
int k3_irq_ops(void)
{
    if (k3_irq_active_line() != -1 || k3t_read(15) != 1)
        return -1;
    if (k3_irq_decode_pending(129) != 2188 ||
        k3_irq_decode_active(1, 6, 7, 7) != 7 ||
        k3_irq_decode_active(1, 6, 7, 0) != -1 ||
        k3_irq_decode_active(1, 6, 8, 8) != -1 ||
        k3_irq_decode_active(1, 5, 0, 0) != -1 ||
        k3_irq_decode_active(0, 6, 0, 0) != -1)
        return -2;

    /* MMIO 6007 raises IRQ 0 immediately. Entry acknowledges the edge
     * before calling the observer. Dispatch must preserve the frame. */
    arch_local_irq_disable();
    k3_install_irq(observe_irq);
    *(volatile int *)6007 = 4;
    if (k3_irq_pending() != 1 || events)
        return -3;
    arch_local_irq_enable();
    arch_local_irq_disable();
    if (events != 1 || failure || k3_irq_active_line() != -1)
        return -4;
    return 42;
}
