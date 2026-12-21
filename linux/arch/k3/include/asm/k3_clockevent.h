/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_CLOCKEVENT_H
#define K3_CLOCKEVENT_H
#include <asm/k3_hrtimer.h>

/* Clockevent scales convert ns to ticks by mult / 3^shift. The inverse
 * follows cev_delta2ns: saturate a shifted latch before division, round
 * minima up and avoid overshooting a fast device's maximum latch. */
static inline __k3_u54 k3_cev_delta(unsigned long latch, unsigned int mult,
				    unsigned int shift, bool ismax)
{
	__k3_u54 scale = { 0, 0 }, ticks = { latch, 0 };
	__k3_u54 zero = { 0, 0 }, bias = { mult - 1U, 0 }, value, rounded;

	if (!mult || shift >= 54)
		__builtin_trap();
	if (shift < 27)
		scale.low = 1UL << shift;
	else
		scale.high = 1UL << (shift - 27);
	if (!k3_u54_muladd_shr(&ticks, &scale, &zero, 0, &value))
		value = (__k3_u54){ ULONG_MAX, ULONG_MAX };
	if ((!ismax || scale.high || mult <= scale.low) &&
	    k3_u54_add(&value, &bias, &rounded) &&
	    (rounded.high != ULONG_MAX || rounded.low != ULONG_MAX))
		value = rounded;
	k3_u54_div_word(&value, mult);
	if (!value.high && value.low < 1000)
		value.low = 1000;
	return value;
}

static inline bool k3_cev_less(__k3_u54 a, __k3_u54 b)
{
	return a.high < b.high || (a.high == b.high && a.low < b.low);
}

/* Keep the full product through the trit shift. The hardware setter
 * accepts a single natural limb, so never send a truncated interval. */
static inline bool k3_cev_ticks(__k3_u54 ns, unsigned int mult, unsigned int shift,
				unsigned long *out)
{
	__k3_u54 factor = { mult, 0 }, zero = { 0, 0 }, ticks;
	if (!mult || shift >= 54 ||
	    !k3_u54_muladd_shr(&ns, &factor, &zero, shift, &ticks) || ticks.high)
		return false;
	*out = ticks.low;
	return true;
}
#endif
