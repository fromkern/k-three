/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_RESOURCE_RANGE_H
#define K3_RESOURCE_RANGE_H
#include <asm/k3_ioport.h>
#include <asm/page.h>
#include <vdso/limits.h>

static inline bool k3_resource_all(const k3_resource_flags_t *src, k3_resource_flags_t mask)
{
    struct k3_task_flags snapshot;
    k3_task_flags_copy(&snapshot, &src->bits);
    return (snapshot.words[0] & mask.bits.words[0]) == mask.bits.words[0] &&
           (snapshot.words[1] & mask.bits.words[1]) == mask.bits.words[1];
}

static inline bool k3_resource_pages(unsigned long pfn, unsigned long count,
                                     unsigned long *start, unsigned long *end)
{
    unsigned long last = ULONG_MAX / PAGE_SIZE;
    if (!count || pfn > last || count - 1 > last - pfn)
        return false;
    *start = pfn * PAGE_SIZE;
    *end = (pfn + count - 1) * PAGE_SIZE + (PAGE_SIZE - 1);
    return true;
}
#endif
