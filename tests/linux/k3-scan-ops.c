// SPDX-License-Identifier: GPL-2.0
#include <linux/mm.h>
#include <linux/rmap.h>
#include <asm/k3_scan.h>

int k3_scan_ops(void)
{
    const unsigned long max = 7625597484986UL;
    unsigned int flags = TTU_SYNC | TTU_BATCH_FLUSH | TTU_SPLIT_HUGE_PMD;

    if (!(flags & TTU_SYNC) || !(flags & TTU_SPLIT_HUGE_PMD) ||
        !(flags & TTU_BATCH_FLUSH) ||
        (flags & (TTU_USE_SHARED_ZEROPAGE | TTU_IGNORE_MLOCK |
                  TTU_HWPOISON | TTU_RMAP_LOCKED)))
        return 1;
    if (k3_scan_weight(0, 0, 200) != 200 ||
        k3_scan_weight(0, 41, 100) != 295 ||
        k3_scan_weight(41, 0, 100) != 149)
        return 2;
    if (k3_scan_weight(max, max, 200) != 399 ||
        k3_scan_weight(0, max, 200) != 599 ||
        k3_scan_weight(max, 0, 200) != 299)
        return 3;
    if (k3_scan_scale(1, 1, 3, 0) != 0 || k3_scan_scale(1, 1, 3, 1) != 1 ||
        k3_scan_scale(max, 299, 299, 1) != max ||
        k3_scan_scale(max, 2, 3, 0) != 5083731656657UL ||
        k3_scan_scale(max, 2, 3, 1) != 5083731656658UL)
        return 4;
    return 0;
}
