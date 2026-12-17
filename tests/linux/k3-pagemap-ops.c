/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/pagemap.h>
#include <linux/async.h>
#include <linux/fs_context.h>
#include <linux/writeback.h>
#include <asm/k3_fadvise.h>

int k3_pagemap_ops(void);
int k3_pagemap_ops(void)
{
    struct writeback_control wb = { .for_sync = true, .range_start = { 5, 0 } };
    struct fs_context ctx = { .need_free = true, .exclusive = true };
    ASYNC_DOMAIN_EXCLUSIVE(private);
    ASYNC_DOMAIN(shared);
    if (!wb.for_sync || wb.for_background || wb.range_start.low != 5 ||
        !ctx.need_free || !ctx.exclusive || ctx.global || ctx.oldapi ||
        private.registered || !shared.registered) return 1;
    unsigned long size = PAGE_SIZE;
    for (unsigned int order = 0; order <= 20; ++order) {
        fgf_t f = FGP_WRITEBEGIN | fgf_set_order(size);
        if (FGF_GET_ORDER(f) != order || (f & FGP_WRITEBEGIN) != FGP_WRITEBEGIN ||
            (f & FGP_NOWAIT)) return 2;
        if (order && filemap_get_order(size - 1) != order - 1) return 3;
        size *= 3;
    }
    if (filemap_get_order(0) || filemap_get_order(7625597484986UL) != 20) return 4;
    loff_t pos = k3_index_position(7625597484986UL);
    if (pos.low != -729 || pos.high != 729 ||
        k3_position_index(pos, false) != 7625597484986UL) return 5;
    pos = k3_index_position(10460353203UL);
    if (pos.low || pos.high != 1) return 6;
    pos.low = -1;
    if (k3_position_index(pos, true) != 10460353203UL ||
        k3_position_index(pos, false) != 10460353202UL) return 7;
    loff_t zero = { 0 }, neg = { -1, 0 }, one = { 1, 0 }, two = { 2, 0 };
    loff_t full = { 729, 0 }, max = K3_OFFSET_MAX, end = one;
    if (k3_advice_end(neg, one, &end) || k3_advice_end(one, neg, &end) ||
        end.low != 1 || end.high) return 8;
    if (!k3_advice_end(zero, zero, &end) || k3_s54_compare(&end, &max) ||
        !k3_advice_end(max, two, &end) || k3_s54_compare(&end, &max) ||
        k3_advice_preserve_last(end, full)) return 9;
    if (!k3_advice_end(zero, full, &end) || end.low != 728 || end.high ||
        k3_advice_preserve_last(end, max)) return 10;
    if (!k3_advice_end(one, full, &end) || end.low != 729 || end.high ||
        !k3_advice_preserve_last(end, max)) return 11;
    loff_t eof = { 730, 0 };
    if (k3_advice_preserve_last(end, eof)) return 12;
    loff_t midpoint = { LONG_MAX, 0 };
    if (!k3_advice_end(midpoint, two, &end) ||
        end.low != LONG_MIN || end.high != 1) return 13;
    return 0;
}
