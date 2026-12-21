/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_CLOCK_DELTA_H
#define K3_CLOCK_DELTA_H

#include <asm/k3_math54.h>

/* A native counter spans 3^width ticks, 1 <= width <= 54. A low limb
 * with a negative balanced representation is still a natural residue. */
static inline bool k3_clock_span(__k3_u54 mask)
{
	unsigned long span;
	if (mask.high && mask.low != ULONG_MAX)
		return false;
	if (mask.high == ULONG_MAX || (!mask.high && mask.low == ULONG_MAX))
		return true;
	span = (mask.high ? mask.high : mask.low) + 1UL;
	if (span == 1)
		return false;
	while (!(span % 3))
		span /= 3;
	return span == 1;
}

static inline __k3_u54 k3_cycle_distance(__k3_u54 now, __k3_u54 last,
					 __k3_u54 mask)
{
	__k3_u54 delta;
	delta.low = now.low - last.low;
	delta.high = now.high - last.high - (now.low < last.low);
	if (mask.low != ULONG_MAX)
		delta.low %= mask.low + 1UL;
	if (mask.high != ULONG_MAX)
		delta.high %= mask.high + 1UL;
	return delta;
}

static inline bool k3_cycle_after(__k3_u54 a, __k3_u54 b)
{
	return a.high > b.high || (a.high == b.high && a.low > b.low);
}

static inline __k3_u54 k3_scaled_cycles(__k3_u54 cycles, unsigned int mult,
					unsigned int shift)
{
	__k3_u54 factor = { mult, 0 }, zero = { 0, 0 }, result;
	if (!k3_u54_muladd_shr(&cycles, &factor, &zero, shift, &result))
		__builtin_trap();
	return result;
}

/* The rollback threshold uses three independently truncated fractions,
 * including for an odd native counter period. */
static inline __k3_u54 k3_raw_limit(__k3_u54 mask)
{
	__k3_u54 total = { 0, 0 };
	int i;
	for (i = 0; i < 3; i++) {
		k3_u54_div_word(&mask, 2);
		if (!k3_u54_add(&total, &mask, &total))
			__builtin_trap();
	}
	return total;
}
#endif
