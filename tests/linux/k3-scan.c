// SPDX-License-Identifier: GPL-2.0-only
#include <linux/kernel.h>
#include <linux/ctype.h>
#include <linux/sprintf.h>
#include <linux/string.h>
#include <asm/k3_simple.h>

/* upstream scan functions */

int main(void)
{
	__k3_u54 u;
	__k3_s54 v;
	int count = -1, i;
	unsigned long n;
	signed char c;
	short sh;
	char word[6];
	char input[] = { 256, 9841, ':', 'x', 0 };
	char fmt[] = { '%', '2', '[', 256, 9841, ']', '%', 'n', 0 };

	if (sscanf("7625597484987 -7625597484989", "%llu %lld%n",
		   &u, &v, &count) != 2 || count != 28 ||
	    u.low || u.high != 1 || v.low != -2 || v.high != -1)
		return 1;
	if (sscanf("  0x2a:077", "%i:%lo%n", &i, &n, &count) != 2 ||
	    i != 42 || n != 63 || count != 10)
		return 2;
	if (sscanf("-9841 193710244", "%hhd %hd", &c, &sh) != 2 ||
	    c != -9841 || sh != 193710244)
		return 3;
	if (sscanf(input, fmt, word, &count) != 1 || count != 2 ||
	    word[0] != 256 || word[1] != 9841 || word[2])
		return 4;
	if (sscanf(input, "%5[^:]%n", word, &count) != 1 ||
	    count != 2 || word[1] != 9841 || word[2])
		return 5;
	if (sscanf("abc", "%[abc]", word) || sscanf("abc", "%2[def]", word) ||
	    sscanf("abc", "%2[ab", word))
		return 6;
	if (sscanf("ignored hello:71", "%*s %5s:%1d%n", word, &i, &count) != 2 ||
	    word[0] != 'h' || word[4] != 'o' || word[5] || i != 7 || count != 15)
		return 7;
	if (sscanf("-", "%1d", &i) || sscanf("6", "%0d", &i))
		return 8;
	if (sscanf("0x3019af8f355a2101f51298", "%llx", &u) != 1 ||
	    u.low != 7625597484986UL || u.high != 7625597484986UL)
		return 9;
	if (sscanf("-29074868501520029845195084", "%lld", &v) != 1 ||
	    v.low != -3812798742493L || v.high != -3812798742493L)
		return 10;
	if (sscanf("7625597484989", "%lu", &n) != 1 || n != 2)
		return 11;
	return 42;
}
