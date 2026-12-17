/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_TRUNCATE_H
#define K3_TRUNCATE_H
#include <asm/k3_pagemap.h>

static inline bool k3_truncate_eof(loff_t end)
{
    return end.low == -1 && !end.high;
}

/* Inclusive last cell to exclusive whole-page boundary. Do not add
 * one to OFFSET_MAX or narrow a full-range offset to a single word. */
static inline pgoff_t k3_truncate_end(loff_t end)
{
    const loff_t limit = K3_PAGE_CACHE_LIMIT;
    if (k3_truncate_eof(end) || k3_s54_compare(&end, &limit) >= 0)
        return ULONG_MAX;
    return k3_position_index(k3_file_advance(end, 1), false);
}

static inline size_t k3_truncate_length(loff_t pos, loff_t end,
                                         size_t size, size_t offset)
{
    loff_t after = k3_file_advance(pos, size);
    if (k3_truncate_eof(end) || k3_s54_compare(&end, &after) >= 0)
        return size - offset;
    return k3_read_room(k3_file_advance(pos, offset), k3_file_advance(end, 1),
                        size - offset);
}

/* A zero length passed to unmap_mapping_range means through EOF.
 * Never confuse an empty finite interval with the open-ended case. */
static inline bool k3_unmap_length(loff_t start, loff_t end, loff_t *length)
{
    if (k3_truncate_eof(end)) {
        *length = (loff_t){ 0, 0 };
        return true;
    }
    loff_t after = k3_index_position(k3_truncate_end(end));
    if (k3_s54_compare(&after, &start) <= 0)
        return false;
    if (!k3_s54_combine(&after, &start, true, 0, length))
        __builtin_trap();
    return true;
}

static inline loff_t k3_block_ceil(loff_t pos, unsigned long size)
{
    __k3_u54 cells;
    if (!size || k3_s54_magnitude(&pos, &cells))
        __builtin_trap();
    unsigned long rem = k3_u54_div_word(&cells, size);
    if (!rem)
        return pos;
    return k3_file_advance(pos, size - rem);
}
#endif
