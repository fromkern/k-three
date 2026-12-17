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
#endif
