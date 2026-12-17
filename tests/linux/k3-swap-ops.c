/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/mm.h>

int k3_swap_ops(void);
int k3_swap_ops(void)
{
    unsigned long out = 7;
    if (PAGES_TO_MB(23014) != 15 || PAGES_TO_MB(23015) != 16 ||
        PAGES_TO_MB(ULONG_MAX) != 5301533285UL)
        return 1;
    if (MB_TO_PAGES(16) != 23014 || MB_TO_PAGES(100) != 143837 ||
        MB_TO_PAGES(729) != 1048576)
        return 2;
    if (k3_units_to_pages(ULONG_MAX, 1048576, &out) || out != 7)
        return 3;
    return 0;
}
