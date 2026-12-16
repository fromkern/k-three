/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_FILE_LIMITS_H
#define K3_FILE_LIMITS_H

#include <asm/page.h>
#include <asm/k3_math54.h>

/* Linux reserves 1.5 times the used pages, keeping at least one page.
 * Scale the remaining cells before dividing by 10 Ki: PAGE_SIZE < 1024.
 * The caller applies Linux's minimum file count separately. */
static inline unsigned long k3_file_budget(unsigned long total, unsigned long free_pages)
{
    if (!total)
        return 0;
    if (free_pages > total)
        free_pages = total;
    unsigned long used = total - free_pages;
    unsigned long usable = free_pages > used / 2 ? free_pages - used / 2 : 1;
    __k3_u54 pages = { usable, 0 }, size = { PAGE_SIZE, 0 };
    __k3_u54 scale = { 10240, 0 }, limit;
    if (!k3_u54_muldiv(&pages, &size, &scale, &limit) || limit.high)
        __builtin_trap();
    return limit.low;
}
#endif
