/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * arch/k3/include/asm/timex.h
 *
 * Architecture-specific clock and cycle counter support for K-Three.
 */

#ifndef _ASM_K3_TIMEX_H
#define _ASM_K3_TIMEX_H

#include <asm/processor.h>

#define CLOCK_TICK_RATE 100 /* 100 Hz timer tick */

typedef unsigned long cycles_t;

#ifdef __K3_NATIVE_T27__
/* Supervisor identity mapping of IO_SYS_TICKS_L. The high register
 * saturates, so only the low nine trits are a wrapping counter. This
 * deterministic sample does not provide entropy or elapsed wall time. */
#define K3_CYCLE_MODULUS 19683UL
static inline cycles_t get_cycles(void)
{
    int low = *(const volatile int *)6013;
    return low < 0 ? (unsigned long)(low + 19683) : (unsigned long)low;
}
#else
static inline cycles_t get_cycles(void)
{
    /* Return monotonic ticks count */
    return 0;
}
#endif

#endif /* _ASM_K3_TIMEX_H */
