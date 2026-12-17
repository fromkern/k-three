// SPDX-License-Identifier: GPL-2.0
#include <linux/bsearch.h>

struct k3_pair {
	unsigned long addr;
	unsigned long value;
};

static int compare_addr(const void *key, const void *item)
{
	unsigned long addr = *(const unsigned long *)key;
	const struct k3_pair *entry = item;

	return (addr > entry->addr) - (addr < entry->addr);
}

int k3_bsearch_ops(void)
{
	static const struct k3_pair table[] = {
		{ 0, 8 }, { 3, 6 }, { 4, 1 }, { 81, 4 },
		{ 3812798742494UL, 5 }, { 7625597484986UL, 7 }
	};
	unsigned long keys[] = { 0, 1, 3, 4, 81, 82, 3812798742494UL, 7625597484986UL };
	size_t n, i, j;

	for (n = 0; n <= sizeof(table) / sizeof(table[0]); n++) {
		for (i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
			const struct k3_pair *want = NULL;

			for (j = 0; j < n; j++)
				if (keys[i] == table[j].addr)
					want = table + j;
			if (bsearch(keys + i, table, n, sizeof(*table), compare_addr) != want)
				return 1;
			if (__inline_bsearch(keys + i, table, n, sizeof(*table), compare_addr) != want)
				return 2;
		}
	}
	return 0;
}
