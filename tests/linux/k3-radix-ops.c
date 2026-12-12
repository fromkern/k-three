/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/radix-tree.h>
int k3_radix_ops(void);
int k3_radix_ops(void)
{
    struct radix_tree_iter iter;
    void *slots[27] = {0};
    void **p;
    unsigned int flags = K3_RADIX_TAGGED(2);
    if (flags % RADIX_TREE_ITER_TAGGED != 2) return 1;
    slots[3] = &iter;
    iter.index = 17;
    iter.next_index = 44;
    iter.tags = 1UL + (1UL << 3) + (1UL << 26);
    p = radix_tree_next_slot(slots, &iter, flags);
    if (p != slots + 3 || iter.index != 20) return 2;
    p = radix_tree_next_slot(p, &iter, flags);
    if (p != slots + 26 || iter.index != 43 || iter.tags != 1) return 3;
    if (radix_tree_next_slot(p, &iter, flags)) return 4;
    iter.index = 17;
    iter.tags = 1UL + (1UL << 3);
    if (radix_tree_next_slot(slots, &iter, flags + RADIX_TREE_ITER_CONTIG)) return 5;
    if (radix_tree_next_slot(slots, &iter, 0) != slots + 3 || iter.index != 20) return 6;
    if (radix_tree_next_slot(slots + 3, &iter, RADIX_TREE_ITER_CONTIG) || iter.next_index) return 7;
    if (radix_tree_iter_retry(&iter)) return 8;
    return radix_tree_next_slot(NULL, &iter, flags) != NULL;
}
