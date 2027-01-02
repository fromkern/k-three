/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * arch/k3/include/asm/delay.h
 *
 * Architecture-specific busy-wait delay routines for K-Three.
 */

#ifndef _ASM_K3_DELAY_H
#define _ASM_K3_DELAY_H

static inline void __delay(unsigned long loops)
{
    while (loops--) {
#ifdef __K3_NATIVE_T27__
        __builtin_k3_compiler_barrier();
#else
        __asm__ __volatile__("" : : : "memory");
#endif
    }
}

static inline void udelay(unsigned long usecs)
{
    __delay(usecs * 10);
}

static inline void mdelay(unsigned long msecs)
{
    while (msecs--) {
        udelay(1000);
    }
}

#endif /* _ASM_K3_DELAY_H */
