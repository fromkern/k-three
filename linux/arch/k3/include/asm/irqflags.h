/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * arch/k3/include/asm/irqflags.h
 *
 * Hardware interrupt enable, disable, and flag saving for K-Three Linux.
 */

#ifndef _ASM_K3_IRQFLAGS_H
#define _ASM_K3_IRQFLAGS_H

#ifndef __K3_NATIVE_T27__
/* Historical host simulation only; target preprocessing excludes this file. */
#include "host/irqflags.h"
#else

/* Supervisor reference-control interface; no host VM pointer enters the ABI. */
void arch_local_irq_enable(void);
void arch_local_irq_disable(void);
unsigned long arch_local_save_flags(void);
unsigned long arch_local_irq_save(void);
void arch_local_irq_restore(unsigned long flags);
_Bool arch_irqs_disabled_flags(unsigned long flags);
_Bool arch_irqs_disabled(void);
#endif /* native T27 / host reference */
#endif /* _ASM_K3_IRQFLAGS_H */
