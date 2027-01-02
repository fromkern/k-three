/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _ASM_K3_CACHEFLUSH_H
#define _ASM_K3_CACHEFLUSH_H
#ifndef __K3_NATIVE_T27__
#include "host/cacheflush.h"
#else
/* Reference CPU has no data/instruction cache or write buffer. Ordered stores
 * are visible to the next fetch; retain compiler ordering, without claiming
 * hardware cache maintenance for a future RTL implementation. */
#include <asm/barrier.h>
#define ARCH_IMPLEMENTS_FLUSH_DCACHE_PAGE 0
#define flush_cache_all() barrier()
#define flush_cache_mm(mm) barrier()
#define flush_cache_dup_mm(mm) barrier()
#define flush_cache_range(vma,start,end) barrier()
#define flush_cache_page(vma,addr,pfn) barrier()
#define flush_dcache_page(page) barrier()
#define flush_dcache_mmap_lock(mapping) barrier()
#define flush_dcache_mmap_unlock(mapping) barrier()
#define flush_icache_range(start,end) barrier()
#define flush_icache_pages(vma,page,nr) barrier()
#define flush_cache_vmap(start,end) barrier()
#define flush_cache_vunmap(start,end) barrier()
#endif
#endif
