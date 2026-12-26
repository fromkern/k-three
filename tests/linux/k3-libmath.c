// SPDX-License-Identifier: GPL-2.0-only
#include <linux/gcd.h>
#include <linux/lcm.h>
#include <linux/math64.h>
#include <linux/minmax.h>
#include <linux/log2.h>

/* upstream slot function */

int main(void)
{
	const unsigned long max = -1UL;
	__k3_u54 n = { 11, 0 }, a = { 0, 1 }, b = { 0, 1 }, d = { 1, 0 };
	__k3_u54 wide = { max, max };

	if (gcd(0, max) != max || gcd(max, max - 1) != 1 || gcd(729, 6561) != 729)
		return 1;
	if (lcm(max, 0) || lcm_not_zero(0, max) != max || lcm(6, 9) != 18)
		return 2;
	if (k3_iter_div_u54_rem(&n, 3, &n) != 3 || n.low != 2 || n.high)
		return 3;
	if (k3_iter_div_u54_rem(&a, max, &a) != 1 || a.low != 1 || a.high)
		return 4;
	if (k3_iter_div_u54_rem(&wide, 1, &n) != max || n.low || n.high)
		return 5;
	/* A product of exactly 3^54 overflows the native result by one. */
	k3_u54_muldiv_sat(&b, &b, &d, &d);
	if (d.low != max || d.high != max)
		return 6;
	k3_u54_muldiv_sat(&b, &b, &b, &b);
	if (b.low || b.high != 1)
		return 7;
	n.low = 101;
	if (k3_iter_div_u54_rem(&n, 10, &n) != 10 || n.low != 1 || n.high)
		return 8;
	/* These size classes are numeric, including the actual free span
	 * after SLUB's first allocation on the UP reference machine. */
	if (__pcpu_size_to_slot(0) != 1 || __pcpu_size_to_slot(15) != 1 ||
	    __pcpu_size_to_slot(16) != 2 || __pcpu_size_to_slot(31) != 2 ||
	    __pcpu_size_to_slot(32) != 3 || __pcpu_size_to_slot(63) != 3 ||
	    __pcpu_size_to_slot(64) != 4 || __pcpu_size_to_slot(59040) != 13)
		return 9;
	return 42;
}
