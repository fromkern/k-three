// SPDX-License-Identifier: GPL-2.0-only
#include <linux/kstrtox.h>
#include <asm/k3_simple.h>

int main(void)
{
	const char *hex = "0Xffg";
	char *end;
	__k3_u54 u;
	__k3_s54 s;

	if (simple_strtoul(hex, &end, 0) != 255 || end != hex + 4)
		return -1;
	if (simple_strntoul(hex, &end, 16, 2) || end != hex + 2 ||
	    simple_strntoul(hex, &end, 0, 2) || end != hex + 2)
		return -2;
	if (simple_strntoul(hex, &end, 0, 3) != 15 || end != hex + 3)
		return -3;
	if (simple_strntoul(hex, &end, 0, 0) || end != hex)
		return -4;
	if (simple_strtol("-0778", &end, 0) != -63 || *end != '8' ||
	    simple_strtol("+12", &end, 10) || *end != '+')
		return -5;
	if (simple_strtoul("7625597484987!", &end, 10) || *end != '!')
		return -6;
	u = simple_strtoull("7625597484988", &end, 10);
	if (u.low != 1 || u.high != 1 || *end)
		return -7;
	s = simple_strtoll("-3812798742494", &end, 10);
	if (s.low != 3812798742493 || s.high != -1 || *end)
		return -8;
	u = simple_strtoull("58149737003040059690390169", &end, 10);
	if (u.low || u.high || *end)
		return -9;
	s = k3_simple_strntoll("-123", &end, 10, 3);
	if (s.low != -12 || s.high || *end != '3')
		return -10;
	return 42;
}
