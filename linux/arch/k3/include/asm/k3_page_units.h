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

/* Parse a KiB limit into whole pages. Leave the old limit untouched
 * when the result cannot be represented in a native page count. */
static inline _Bool k3_kib_to_pages(unsigned long kib, unsigned long *pages)
{
    unsigned long whole = kib / PAGE_SIZE;
    unsigned long tail = (kib % PAGE_SIZE) * 1024UL / PAGE_SIZE;
    if (whole > (0UL - 1UL - tail) / 1024UL)
        return 0;
    *pages = whole * 1024UL + tail;
    return 1;
}
#endif
