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
