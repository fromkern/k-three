/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_ASM_CACHE_H
#define K3_ASM_CACHE_H
/* Reference executor has no data cache or write buffer. Object alignment is
 * one native word; these layout units do not describe an RTL cache line. */
#define L1_CACHE_BYTES 1
#define L1_CACHE_SHIFT 0
#define SMP_CACHE_BYTES 1
#define ARCH_DMA_MINALIGN 1
#define ARCH_SLAB_MINALIGN 1
#endif
