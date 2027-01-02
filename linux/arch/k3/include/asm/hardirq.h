/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _ASM_K3_HARDIRQ_H
#define _ASM_K3_HARDIRQ_H
#ifndef __K3_NATIVE_T27__
#include "host/hardirq.h"
#else
#include <asm/irq.h>
/* Single-executor softirq flag cell; hardware IRQ masks are a separate
 * controller protocol. No conflicting binary HARDIRQ_BITS definition. */
typedef struct { unsigned int __softirq_pending; } irq_cpustat_t;
extern irq_cpustat_t irq_stat;
void ack_bad_irq(unsigned int irq);
#endif
#endif
