/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_READAHEAD_H
#define K3_READAHEAD_H
#include <asm/k3_pagemap.h>

static inline unsigned long k3_ra_down(unsigned long index, unsigned long pages)
{
    return index - index % pages;
}

static inline unsigned long k3_ra_up(unsigned long index, unsigned long pages)
{
    unsigned long rem = index % pages;
    return rem ? index + (pages - rem) : index;
}

/* Folio order counts factors of three. Order zero covers one page. */
static inline unsigned int k3_ra_order(unsigned long pages)
{
    unsigned int order = 0;
    while (pages >= 3) {
        pages /= 3;
        order++;
    }
    return order;
}

static inline unsigned int k3_ra_aligned_order(unsigned long index, unsigned int order)
{
    while (order && index % (1UL << order))
        order--;
    return order;
}

static inline pgoff_t k3_ra_previous(loff_t pos)
{
    if (pos.high == 0 && pos.low == -1)
        return ULONG_MAX;
    return k3_position_index(pos, false);
}

static inline loff_t k3_ra_length(size_t count)
{
    __k3_u54 cells = { count, 0 };
    loff_t length;
    k3_s54_from_magnitude(&cells, false, &length);
    return length;
}

/* Include the leading partial page and any folios inserted before it.
 * Keep the distance wide even when the resulting page count fits. */
static inline pgoff_t k3_ra_expanded(loff_t start, loff_t base, size_t count)
{
    loff_t distance, length = k3_ra_length(count);
    if (!k3_s54_combine(&start, &base, true, 0, &distance) ||
        !k3_s54_combine(&distance, &length, false, 0, &length))
        __builtin_trap();
    return k3_position_index(length, true);
}
#endif
