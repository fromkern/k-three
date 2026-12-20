// SPDX-License-Identifier: GPL-2.0-only
/* Test inputs for the upstream forward and reverse memblock walkers. */
static struct memblock_region ram[4], reserved[3];

static int check(int reverse)
{
	struct k3_mem_cursor cursor;
	unsigned long starts[] = { 729, 3000, 7100, 3812798742494UL, 3812798742500UL };
	unsigned long ends[] = { 900, 5100, 8000, 3812798742496UL, 3812798742514UL };
	phys_addr_t start, end;
	int i = 0;
	if (reverse) {
		for_each_free_mem_range_reverse(cursor, NUMA_NO_NODE, MEMBLOCK_NONE, &start, &end, NULL) {
			if (i >= 5 || start != starts[4 - i] || end != ends[4 - i])
				return -2;
			i++;
		}
	} else {
		for_each_free_mem_range(cursor, NUMA_NO_NODE, MEMBLOCK_NONE, &start, &end, NULL) {
			if (i >= 5 || start != starts[i] || end != ends[i])
				return -3;
			i++;
		}
	}
	return i == 5 ? 0 : -4;
}

int main(void)
{
	ram[0].base = 729;
	ram[0].size = 7271;
	ram[1].base = 9000;
	ram[1].size = 300;
	ram[1].flags = MEMBLOCK_NOMAP;
	ram[2].base = 9500;
	ram[2].size = 200;
	ram[2].flags = MEMBLOCK_DRIVER_MANAGED;
	ram[3].base = 3812798742494UL;
	ram[3].size = 20;
	reserved[0].base = 900;
	reserved[0].size = 2100;
	reserved[1].base = 5100;
	reserved[1].size = 2000;
	reserved[2].base = 3812798742496UL;
	reserved[2].size = 4;
	memblock.memory.cnt = 4;
	memblock.memory.regions = ram;
	memblock.reserved.cnt = 3;
	memblock.reserved.regions = reserved;
	if (check(0)) return -5;
	if (check(1)) return -6;
	return 42;
}
