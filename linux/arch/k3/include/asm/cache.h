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

#ifdef __K3_NATIVE_T27__
/* Linux mark_readonly() leaves this data writable on architectures
 * without strict kernel RWX. It must survive free_initmem(). Never use
 * this placement with a configuration expecting page protection. */
#if defined(CONFIG_STRICT_KERNEL_RWX) || defined(CONFIG_STRICT_MODULE_RWX)
#error K3 requires separate protected post-init data mappings for strict RWX
#endif
/* The one-cell reference cache line is already the natural alignment. */
#if SMP_CACHE_BYTES != 1
#error K3 cacheline placement requires explicit object alignment
#endif
#define __cacheline_aligned __section(".data")
#define __ro_after_init __section(".data")
#endif
#endif
