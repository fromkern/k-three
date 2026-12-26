// SPDX-License-Identifier: GPL-2.0
#include <linux/fs.h>
#include <asm/k3_offsets.h>

/* upstream sync_file_range bounds */

int main(void)
{
	const loff_t zero = { }, one = { 1, 0 }, two = { 2, 0 }, neg = { -1, 0 };
	const loff_t near = { LONG_MAX, 0 }, max = OFFSET_MAX;
	const loff_t limit = K3_PAGE_CACHE_LIMIT;
	loff_t last = two, start;

	if (k3_sync_window(neg, one, 0, &last) != -EINVAL ||
	    k3_sync_window(one, neg, 0, &last) != -EINVAL ||
	    k3_sync_window(one, max, 0, &last) != -EINVAL ||
	    k3_sync_window(max, one, 0, &last) != -EINVAL ||
	    k3_sync_window(zero, one, 8, &last) != -EINVAL ||
	    k3_sync_window(zero, one, UINT_MAX, &last) != -EINVAL ||
	    k3_sync_window(limit, one, 7, &last) || last.high || last.low != 2)
		return 1;
	for (unsigned int flags = 0; flags < 8; flags++)
		if (k3_sync_window(near, two, flags, &last) != 1 ||
		    last.high != 1 || last.low != -LONG_MAX)
			return 2;
	if (k3_sync_window(zero, zero, 0, &last) != 1 ||
	    k3_s54_compare(&last, &max))
		return 3;
	if (!k3_s54_combine(&limit, &two, true, 0, &start) ||
	    k3_sync_window(start, one, 7, &last) != 1 ||
	    k3_s54_compare(&last, &start))
		return 4;
	if (k3_sync_window(start, two, 7, &last) != 1 ||
	    k3_s54_compare(&last, &max))
		return 5;
	return 42;
}
