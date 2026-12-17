/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_LARGE_GFP_H
#define K3_LARGE_GFP_H
#include <linux/gfp.h>
#include <asm/k3_task_flags.h>

static inline gfp_t k3_large_gfp(gfp_t flags)
{
    return k3_flags_word_clear(flags & __GFP_BITS_MASK, __GFP_DMA32 | __GFP_HIGHMEM);
}
#endif
