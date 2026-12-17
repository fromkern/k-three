/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_FADVISE_H
#define K3_FADVISE_H
#include <asm/k3_pagemap.h>

/* A zero length means through EOF. Form the inclusive endpoint directly
 * so the last representable cell never requires a one-past address. */
static inline bool k3_advice_end(loff_t offset, loff_t len, loff_t *end)
{
    const loff_t zero = { 0, 0 }, one = { 1, 0 };
    loff_t span, last;
    int sign = k3_s54_compare(&len, &zero);
    if (sign < 0 || k3_s54_compare(&offset, &zero) < 0)
        return false;
    if (!sign || !k3_s54_combine(&len, &one, true, 0, &span) ||
        !k3_s54_combine(&offset, &span, false, 0, &last))
        last = K3_OFFSET_MAX;
    *end = last;
    return true;
}

/* The final partial page may be invalidated only at EOF. A saturated
 * upper bound covers every real page, including the final partial one. */
static inline bool k3_advice_preserve_last(loff_t end, loff_t size)
{
    const loff_t limit = K3_PAGE_CACHE_LIMIT, one = { 1, 0 };
    loff_t after;
    __k3_u54 cells;
    if (k3_s54_compare(&end, &limit) >= 0)
        return false;
    if (!k3_s54_combine(&end, &one, false, 0, &after) ||
        k3_s54_magnitude(&after, &cells))
        __builtin_trap();
    return k3_s54_compare(&after, &size) && k3_u54_div_word(&cells, PAGE_SIZE);
}
#endif
