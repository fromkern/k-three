/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/pagemap.h>
#include <asm/k3_readahead.h>

int k3_readahead_ops(void);
int k3_readahead_ops(void)
{
    if (k3_ra_up(81, 27) != 81 || k3_ra_up(82, 27) != 108 ||
        k3_ra_down(80, 27) != 54 || k3_ra_down(81, 27) != 81)
        return 1;
    if (k3_ra_order(80) != 3 || k3_ra_order(81) != 4 ||
        k3_ra_aligned_order(0, 5) != 5 || k3_ra_aligned_order(54, 5) != 3 ||
        k3_ra_aligned_order(9, 1) != 1 || k3_ra_aligned_order(10, 4))
        return 2;
    loff_t base = k3_index_position(4000000000000UL);
    if (k3_ra_previous((loff_t){ -1, 0 }) != ULONG_MAX ||
        k3_ra_previous(base) != 4000000000000UL)
        return 3;
    loff_t start = k3_index_position(4000000000002UL);
    if (k3_ra_expanded(start, base, 729) != 3 ||
        k3_ra_expanded(start, base, 730) != 4 ||
        k3_ra_expanded(start, base, ULONG_MAX) != 10460353205UL)
        return 4;
    loff_t length = k3_ra_length(ULONG_MAX);
    if (length.low != -1 || length.high != 1)
        return 5;
    return 0;
}
