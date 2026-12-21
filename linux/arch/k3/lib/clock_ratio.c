// SPDX-License-Identifier: GPL-2.0-only
/* Native counterpart of kernel/time/clocksource.c:clocks_calc_mult_shift. */
#include <linux/clocksource.h>

void clocks_calc_mult_shift(clock_factor_t *mult, clock_factor_t *shift,
			    clock_factor_t from, clock_factor_t to,
			    clock_factor_t maxsec)
{
	clock_cycle_t seconds = { maxsec, 0 }, rate = { from, 0 };
	clock_cycle_t range, product, zero = { 0, 0 };
	int sft;

	if (!from || !to)
		__builtin_trap();
	/* The range is a product of two natural cells. Search from the
	 * highest precision and check the actual rounded multiplier over
	 * this entire interval, without discarding an intermediate limb. */
	k3_u54_mul_wrap(&seconds, &rate, &range);
	for (sft = 27; sft >= 0; sft--) {
		unsigned long factor;
		clock_cycle_t scale;

		if (!k3_clock_ratio(to, from, sft, true, &factor) || !factor)
			continue;
		scale = (clock_cycle_t){ factor, 0 };
		if (k3_u54_muladd_shr(&range, &scale, &zero, 0, &product)) {
			*mult = factor;
			*shift = sft;
			return;
		}
	}
	/* No representable nonzero pair meets the requested range. */
	__builtin_trap();
}
