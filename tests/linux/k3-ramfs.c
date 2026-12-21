// SPDX-License-Identifier: GPL-2.0-or-later
#include <linux/sched.h>
#include <linux/pagemap.h>

/* upstream ramfs mapping size */

int main(void)
{
	size_t words = 0;
	loff_t last = { -1, 1 }, too_big = { 0, 1 }, negative = { -1, 0 };

	if (!ramfs_mapping_size(last, &words) || words != ULONG_MAX)
		return 1;
	if (ramfs_mapping_size(too_big, &words) || ramfs_mapping_size(negative, &words))
		return 2;
	if (k3_position_index(last, true) != 10460353203UL)
		return 3;
	for (size_t i = 728; i <= 730; ++i) {
		loff_t length = { i, 0 };

		if (!ramfs_mapping_size(length, &words) || words != i)
			return 4;
		if (k3_position_index(length, true) != (i > 729 ? 2 : 1))
			return 5;
	}
	return 42;
}
