#ifndef _ASM_K3_IRQ_H
#define _ASM_K3_IRQ_H
#ifndef __K3_NATIVE_T27__
#include "host/irq.h"
#else
/* Eight hardware lines; faults/syscalls are exceptions, not fake IRQ lines. */
#define K3_IRQ_TIMER 0
#define K3_NR_IRQS 8
#define NR_IRQS K3_NR_IRQS
#ifndef __ASSEMBLY__
#include <k3/control.h>

struct pt_regs;
unsigned int k3_irq_decode_pending(unsigned int mask);
unsigned int k3_irq_pending(void);
void k3_install_irq(void (*handler)(struct pt_regs *));
void do_IRQ(struct pt_regs *regs);

/* Entry already consumed one pending edge. The active line is latched
 * until ERET, even if the same source has raised a new edge meanwhile. */
static inline int k3_irq_decode_active(int valid, int reason, int code, int line)
{
    if (valid != 1 || reason != 6 || line < 0 || line >= K3_NR_IRQS || code != line)
        return -1;
    return line;
}

static inline int k3_irq_active_line(void)
{
    return k3_irq_decode_active(k3t_read(31), k3t_read(10), k3t_read(9), k3t_read(29));
}
#endif
#endif
#endif
