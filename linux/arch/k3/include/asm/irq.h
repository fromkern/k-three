#ifndef _ASM_K3_IRQ_H
#define _ASM_K3_IRQ_H
#ifndef __K3_NATIVE_T27__
#include "host/irq.h"
#else
/* Eight hardware lines; faults/syscalls are exceptions, not fake IRQ lines. */
#define K3_IRQ_TIMER 0
#define K3_NR_IRQS 8
#define NR_IRQS K3_NR_IRQS
unsigned int k3_irq_decode_pending(unsigned int mask);
unsigned int k3_irq_pending(void);
#endif
#endif
