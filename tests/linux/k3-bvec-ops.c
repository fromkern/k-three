/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/bvec.h>

int k3_bvec_ops(void);
int k3_bvec_ops(void)
{
    static struct page pages[5];
    struct bio_vec vec;
    struct bvec_iter_all cursor;
    struct bio_vec *part = bvec_init_iter_all(&cursor);

    bvec_set_page(&vec, pages, 731, 1457);
    bvec_advance(&vec, &cursor);
    if (part->bv_page != &pages[1] || part->bv_offset != 728 ||
        part->bv_len != 1 || cursor.done != 1 || cursor.idx) return 1;
    bvec_advance(&vec, &cursor);
    if (part->bv_page != &pages[2] || part->bv_offset ||
        part->bv_len != 729 || cursor.done != 730 || cursor.idx) return 2;
    bvec_advance(&vec, &cursor);
    if (part->bv_page != &pages[3] || part->bv_offset ||
        part->bv_len != 1 || cursor.done || cursor.idx != 1) return 3;
    bvec_set_page(&vec, pages, 729, 2916);
    bvec_advance(&vec, &cursor);
    if (part->bv_page != &pages[4] || part->bv_offset ||
        part->bv_len != 729 || cursor.done || cursor.idx != 2) return 4;
    return 0;
}
