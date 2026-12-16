/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_PAGEMAP_H
#define K3_PAGEMAP_H
#include <asm/k3_offsets.h>

/* The file index spans 27 natural trits. Split at 3^21 before multiplying
 * by the 729-cell page size, then normalize to balanced signed limbs. */
static inline loff_t k3_index_position(pgoff_t index)
{
    __k3_u54 words = { index * PAGE_SIZE, index / 10460353203UL };
    loff_t result;
    k3_s54_from_magnitude(&words, 0, &result);
    return result;
}

static inline pgoff_t k3_position_index(loff_t pos, bool ceil)
{
    __k3_u54 words;
    if (k3_s54_magnitude(&pos, &words))
        __builtin_trap();
    unsigned long rem = k3_u54_div_word(&words, PAGE_SIZE);
    if (words.high || (ceil && rem && words.low == 7625597484986UL))
        __builtin_trap();
    return words.low + (ceil && rem);
}

/* An inclusive range may extend beyond the cache, notably OFFSET_MAX.
 * The last pgoff_t is reserved, so no real folio can match a range
 * starting there. Reject negative starts in k3_position_index as usual. */
static inline pgoff_t k3_cache_range_index(loff_t pos)
{
    const loff_t limit = K3_PAGE_CACHE_LIMIT;
    if (k3_s54_compare(&pos, &limit) >= 0)
        return ULONG_MAX;
    return k3_position_index(pos, false);
}

/* File block sizes are measured in cells and need not divide 3^27.
 * Advance to the strictly following boundary without narrowing pos. */
static inline bool k3_next_file_block(loff_t pos, unsigned long size, loff_t *next)
{
    __k3_u54 magnitude;
    if (!size || k3_s54_magnitude(&pos, &magnitude))
        return false;
    __k3_u54 step = { size - k3_u54_div_word(&magnitude, size), 0 };
    loff_t advance;
    k3_s54_from_magnitude(&step, false, &advance);
    return k3_s54_combine(&pos, &advance, false, 0, next);
}

/* Clip a nonnegative read to a folio's origin before invoking the
 * filesystem callback. Never truncate a distance larger than size_t. */
static inline bool k3_folio_read_range(loff_t pos, loff_t base, size_t *offset, size_t *count)
{
    loff_t delta;
    __k3_u54 distance;
    if (!k3_s54_combine(&pos, &base, true, 0, &delta))
        return false;
    bool before = k3_s54_magnitude(&delta, &distance);
    if (distance.high || (before && distance.low >= *count))
        return false;
    if (before)
        *count -= distance.low;
    *offset = before ? 0 : distance.low;
    return true;
}

/* Exclusive end of a read batch in pages, rounded up to the mapping's
 * minimum folio. A partial final group stops at the reserved index. */
static inline pgoff_t k3_read_batch_end(loff_t pos, size_t count, pgoff_t pages)
{
    const loff_t limit = K3_PAGE_CACHE_LIMIT;
    __k3_u54 length = { count, 0 };
    loff_t amount, end;
    if (!pages)
        __builtin_trap();
    k3_s54_from_magnitude(&length, false, &amount);
    if (!k3_s54_combine(&pos, &amount, false, 0, &end) ||
        k3_s54_compare(&end, &limit) >= 0)
        return ULONG_MAX;
    pgoff_t index = k3_position_index(end, true);
    pgoff_t rem = index % pages;
    if (!rem)
        return index;
    pgoff_t extra = pages - rem;
    return index > ULONG_MAX - extra ? ULONG_MAX : index + extra;
}

/* The distance can exceed one word. Cap it before conversion to the
 * iterator's size_t count. Both positions are nonnegative file offsets. */
static inline size_t k3_read_room(loff_t pos, loff_t end, size_t cap)
{
    loff_t diff;
    __k3_u54 length;
    if (!k3_s54_combine(&end, &pos, true, 0, &diff))
        __builtin_trap();
    if (k3_s54_magnitude(&diff, &length))
        return 0;
    return length.high || length.low > cap ? cap : length.low;
}

static inline loff_t k3_file_advance(loff_t pos, size_t count)
{
    __k3_u54 length = { count, 0 };
    loff_t amount, end;
    k3_s54_from_magnitude(&length, false, &amount);
    if (!k3_s54_combine(&pos, &amount, false, 0, &end))
        __builtin_trap();
    return end;
}

/* prev_pos is exclusive. A zero position has no preceding file cell. */
static inline bool k3_same_read_folio(loff_t pos, loff_t prev, size_t size)
{
    __k3_u54 a, b;
    if (k3_s54_magnitude(&pos, &a) || k3_s54_magnitude(&prev, &b) ||
        (!b.low && !b.high))
        return false;
    if (!b.low)
        --b.high;
    --b.low;
    k3_u54_div_word(&a, size);
    k3_u54_div_word(&b, size);
    return a.low == b.low && a.high == b.high;
}

/* Encode three base-three digits in pairs of Boolean trits so FGP flags
 * can be ORed into the low nine slots without changing the order. */
static inline unsigned int k3_fgf_order(unsigned int order)
{
    if (order > 20) __builtin_trap();
    unsigned int flags = 0;
    for (unsigned int unit = 19683; order; unit *= 9) {
        unsigned int digit = order % 3;
        if (digit) flags += digit == 1 ? unit : 3 * unit;
        order /= 3;
    }
    return flags;
}

static inline unsigned int k3_fgf_get_order(unsigned int flags)
{
    unsigned int order = 0;
    flags /= 19683;
    for (unsigned int unit = 1; unit <= 9; unit *= 3) {
        unsigned int pair = flags % 9;
        if (pair == 1) order += unit;
        else if (pair == 3) order += 2 * unit;
        else if (pair) __builtin_trap();
        flags /= 9;
    }
    if (order > 20) __builtin_trap();
    return order;
}
#endif
