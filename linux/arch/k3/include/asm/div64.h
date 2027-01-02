/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * arch/k3/include/asm/div64.h
 *
 * 64-bit integer division support for K-Three.
 */

#ifndef _ASM_K3_DIV64_H
#define _ASM_K3_DIV64_H

#ifdef __K3_NATIVE_T27__
#include <asm/k3_div54.h>
#else
#include <asm-generic/div64.h>
#endif

#endif /* _ASM_K3_DIV64_H */
