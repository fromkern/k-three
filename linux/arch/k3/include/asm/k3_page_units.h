/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_PAGE_UNITS_H
#define K3_PAGE_UNITS_H
#include <asm/page.h>

/* Linux memory reports count 1024 addressable units per KiB. Split
 * before scaling so even ULONG_MAX pages fit and round down only once. */
static inline unsigned long k3_pages_to_kib(unsigned long pages)
{
    _Static_assert(PAGE_SIZE < 1024UL, "T27 sub-KiB page geometry");
    return (pages / 1024UL) * PAGE_SIZE +
           ((pages % 1024UL) * PAGE_SIZE) / 1024UL;
}

/* Both supported units fit in a word even when multiplied by the
 * largest remainder (PAGE_SIZE - 1). Keep output intact on overflow. */
static inline _Bool k3_units_to_pages(unsigned long count, unsigned long unit,
                                      unsigned long *pages)
{
    if (unit != 1024UL && unit != 1024UL * 1024UL)
        __builtin_trap();
    unsigned long whole = count / PAGE_SIZE;
    unsigned long tail = (count % PAGE_SIZE) * unit / PAGE_SIZE;
    if (whole > (0UL - 1UL - tail) / unit)
        return 0;
    *pages = whole * unit + tail;
    return 1;
}

static inline _Bool k3_kib_to_pages(unsigned long kib, unsigned long *pages)
{
    return k3_units_to_pages(kib, 1024UL, pages);
}

static inline unsigned long k3_mib_to_pages(unsigned long mib)
{
    unsigned long pages;
    if (!k3_units_to_pages(mib, 1024UL * 1024UL, &pages))
        __builtin_trap();
    return pages;
}

/* Count complete pages after alignment, capping the exclusive end
 * before it would wrap. Leave start intact if alignment is impossible.
 */
static inline unsigned long k3_random_page_count(unsigned long *start, unsigned long range)
{
    unsigned long gap = (PAGE_SIZE - *start % PAGE_SIZE) % PAGE_SIZE;
    if (gap > 0UL - 1UL - *start || gap > range)
        return 0;
    *start += gap;
    range -= gap;
    if (range > 0UL - 1UL - *start)
        range = 0UL - 1UL - *start;
    return range / PAGE_SIZE;
}
#endif
