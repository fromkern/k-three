// SPDX-License-Identifier: GPL-2.0-only
#include <linux/kernel.h>
#include <linux/ctype.h>
#include <linux/sprintf.h>
#include <linux/string.h>

/* upstream numeric formatter */

static int check(unsigned long n, unsigned int base, unsigned int flags,
		 int width, int precision, const char *want, unsigned int limit)
{
	struct printf_spec spec = { flags, base, precision, width };
	char buf[32];
	char *end;
	int i;

	for (i = 0; i < 32; ++i)
		buf[i] = '!';
	end = number(buf, buf + limit, n, spec);
	for (i = 0; want[i]; ++i)
		if (buf[i] != (i < limit ? want[i] : '!'))
			return 0;
	return end == buf + i && buf[i] == '!';
}

int main(void)
{
	if (!check(0, 8, SPECIAL, -1, -1, "0", 20) ||
	    !check(8, 8, SPECIAL, 5, -1, "  010", 20))
		return -1;
	if (!check(-3812798742493L, 10, SIGN, -1, -1, "-3812798742493", 20) ||
	    !check(7625597484986UL, 10, 0, -1, -1, "7625597484986", 20))
		return -2;
	if (!check(42, 16, SMALL + SPECIAL + ZEROPAD, 8, -1, "0x00002a", 20) ||
	    !check(42, 16, LEFT + SPECIAL + ZEROPAD, 8, -1, "0X2A    ", 20))
		return -3;
	if (!check(42, 10, SIGN + PLUS, 6, 4, " +0042", 3) ||
	    !check(-7, 10, SIGN, 4, -1, "  -7", 0))
		return -4;
	if (spec_flag('0') != ZEROPAD || spec_flag('#') != SPECIAL ||
	    spec_flag('-') != LEFT || spec_flag('z') != 0)
		return -5;
	return 42;
}
