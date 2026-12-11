/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_PAGE_FLAG_LAYOUT_H
#define K3_NATIVE_PAGE_FLAG_LAYOUT_H
#include <generated/bounds.h>
#include <asm/k3_alloc.h>
#if defined(CONFIG_NUMA) || defined(CONFIG_SPARSEMEM) || defined(CONFIG_NUMA_BALANCING) || defined(CONFIG_LRU_GEN) || defined(CONFIG_KASAN_SW_TAGS) || defined(CONFIG_KASAN_HW_TAGS) || defined(CONFIG_ZONE_DMA) || defined(CONFIG_ZONE_DMA32) || defined(CONFIG_HIGHMEM) || defined(CONFIG_ZONE_DEVICE)
#error Native page-flag metadata supports the single-node NORMAL/MOVABLE profile only
#endif
#if MAX_NR_ZONES != 2
#error Native page-flag zone metadata requires NORMAL and MOVABLE zones
#endif
#define ZONES_SHIFT 1
#define ZONES_WIDTH 1
#define SECTIONS_SHIFT 0
#define SECTIONS_WIDTH 0
#define NODES_WIDTH 0
#define KASAN_TAG_WIDTH 0
#define LAST_CPUPID_SHIFT 0
#define LAST_CPUPID_WIDTH 0
#define LRU_REFS_WIDTH 0
#define NR_NON_PAGEFLAG_BITS 1
#define NR_UNUSED_PAGEFLAG_BITS (K3_FLAGS_PER_WORD-NR_PAGEFLAGS-1)
#if NR_PAGEFLAGS+1 > K3_FLAGS_PER_WORD || LRU_GEN_WIDTH != 0
#error Native page flags and metadata exceed the real trit-cell capacity
#endif
#endif
