/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * arch/k3/include/asm/linkage.h
 *
 * Assembly linkage macros and symbol visibility for K-Three.
 */

#ifndef _ASM_K3_LINKAGE_H
#define _ASM_K3_LINKAGE_H

#if defined(__k3cc__) && defined(__K3_NATIVE_T27__)
#define _THIS_IP_ __builtin_k3_current_ip()
#endif

#define __ALIGN .align 4
#define __ALIGN_STR ".align 4"

#endif /* _ASM_K3_LINKAGE_H */
