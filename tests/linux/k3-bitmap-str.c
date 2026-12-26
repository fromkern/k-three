// SPDX-License-Identifier: GPL-2.0-only
#include <linux/bitmap.h>
#include <linux/ctype.h>
#include <linux/errno.h>
#include <linux/err.h>
#include <linux/hex.h>
#include <linux/kernel.h>
#include <linux/overflow.h>
#include <linux/string.h>

/* upstream bitmap text parsers */

int main(void)
{
	unsigned long map[4] = { 0, 0, 0, 71 };

	if (bitmap_parselist("0,26-59:2/4,N", map, 64))
		return 1;
	for (int i = 0; i < 64; i++) {
		bool expected = !i || i == 63 || (i >= 26 && i <= 59 && (i - 26) % 4 < 2);
		if (test_bit(i, map) != expected)
			return 2;
	}
	if (bitmap_parselist("ALL:1/3", map, 64) || !test_bit(63, map) || test_bit(62, map))
		return 3;
	if (bitmap_parselist("1-5:2/1", map, 64) != -EINVAL ||
	    bitmap_parselist("64", map, 64) != -ERANGE ||
	    bitmap_parselist("7625597484987", map, 64) != -EOVERFLOW)
		return 4;
	if (bitmap_parse("1,00200001,8C000001\n", UINT_MAX, map, 65))
		return 5;
	for (int i = 0; i < 65; i++) {
		bool expected = !i || i == 26 || i == 27 || i == 31 ||
				i == 32 || i == 53 || i == 64;
		if (test_bit(i, map) != expected)
			return 6;
	}
	if (bitmap_parse("100000000", 9, map, 64) != -EOVERFLOW ||
	    bitmap_parse("2,0", 3, map, 33) != -EOVERFLOW ||
	    bitmap_parse("0,0,0", 5, map, 64) != -EOVERFLOW ||
	    bitmap_parse("1g", 2, map, 64) != -EINVAL ||
	    bitmap_parse("1g", 1, map, 64) || !test_bit(0, map))
		return 7;
	if (bitmap_parse("", 0, map, 64) || test_bit(0, map) || map[3] != 71)
		return 8;
	return 42;
}
