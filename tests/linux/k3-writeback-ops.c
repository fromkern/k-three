/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/types.h>
#include <asm/k3_page_units.h>
#include <asm/k3_writeback.h>

int k3_writeback_ops(void);
int k3_writeback_ops(void)
{
    unsigned long max = 0UL - 1UL;
    if (k3_wb_position(10, 10, 10) != 59049 ||
        k3_wb_position(10, 9, 10) != 118098 ||
        k3_wb_position(10, 11, 10) != 0)
        return 1;
    if (k3_wb_position(10, 7, 16) != 63696 ||
        k3_wb_position(10, 13, 17) != 54401 ||
        k3_wb_position(10, 17, 17) != 0)
        return 2;
    if (k3_wb_position(2000000000UL, 0, 7000000001UL) != 62827 ||
        k3_wb_position(0, 4000000000000UL, 5000000000001UL) != 28816)
        return 3;
    if (k3_wb_scale(max, max, max, 0) != max ||
        k3_wb_scale(max, max, max, 1) != max - 1UL)
        return 4;
    if (k3_wb_average(3, 5, 1, 1, 8) != 2 ||
        k3_wb_average(max, 128, max, 128, 256) != max)
        return 5;
    if (k3_wb_poll(1) != 1 || k3_wb_poll(15) != 2 ||
        k3_wb_poll(16) != 4 || k3_wb_poll(max) != 2097152UL)
        return 6;
    unsigned long pages = 0;
    if (!k3_kib_to_pages(729, &pages) || pages != 1024 ||
        !k3_kib_to_pages(1, &pages) || pages != 1 ||
        k3_kib_to_pages(max, &pages) || pages != 1)
        return 7;
    __k3_u54 cursor = { max, 2 }, before = cursor;
    __k3_u54 id = k3_bdi_next_id(&cursor);
    if (id.low || id.high != 3 || k3_bdi_compare(cursor, id) ||
        k3_bdi_compare(before, id) >= 0 || k3_bdi_compare(id, before) <= 0)
        return 8;
    return 0;
}
