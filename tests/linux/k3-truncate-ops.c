/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/pagemap.h>
#include <asm/k3_truncate.h>

int k3_truncate_ops(void);
int k3_truncate_ops(void)
{
    loff_t zero = { 0, 0 }, eof = { -1, 0 }, length = { 7, 0 };
    loff_t base = k3_index_position(4000000000000UL);
    if (k3_truncate_end((loff_t){ 727, 0 }) ||
        k3_truncate_end((loff_t){ 728, 0 }) != 1 ||
        k3_truncate_end(eof) != ULONG_MAX ||
        k3_truncate_end(K3_OFFSET_MAX) != ULONG_MAX)
        return 1;
    if (k3_unmap_length(zero, (loff_t){ 727, 0 }, &length) ||
        length.low != 7 || length.high)
        return 2;
    if (!k3_unmap_length(base, k3_file_advance(base, 728), &length) ||
        length.low != 729 || length.high ||
        !k3_unmap_length(base, eof, &length) || length.low || length.high)
        return 3;
    if (k3_truncate_length(base, k3_file_advance(base, 728), 2187, 700) != 29 ||
        k3_truncate_length(base, eof, 2187, 700) != 1487 ||
        k3_truncate_length(base, K3_OFFSET_MAX, 2187, 0) != 2187)
        return 4;
    loff_t aligned = k3_block_ceil(base, 243);
    if (k3_s54_compare(&aligned, &base))
        return 5;
    aligned = k3_block_ceil(k3_file_advance(base, 1), 243);
    if (k3_read_room(base, aligned, PAGE_SIZE) != 243)
        return 6;
    return 0;
}
