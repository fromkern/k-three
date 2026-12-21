/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef K3_TIMECOUNTER_H
#define K3_TIMECOUNTER_H
#include <linux/limits.h>
#include <asm/k3_clock_delta.h>

struct cyclecounter {
	__k3_u54 (*read)(struct cyclecounter *cc);
	__k3_u54 mask;
	unsigned int mult, shift;
};

struct timecounter {
	struct cyclecounter *cc;
	__k3_u54 cycle_last, nsec, mask, frac;
};

/* Counter periods and fixed-point denominators are powers of three.
 * A zero-width fractional part has exactly one possible residue.
 */
static inline __k3_u54 k3_counter_mask(unsigned int width)
{
	if (width > 54)
		__builtin_trap();
	if (width == 54)
		return (__k3_u54){ ULONG_MAX, ULONG_MAX };
	if (width >= 27)
		return (__k3_u54){ ULONG_MAX, (1UL << (width - 27)) - 1 };
	return (__k3_u54){ (1UL << width) - 1, 0 };
}
#define CYCLECOUNTER_MASK(width) k3_counter_mask(width)

static inline __k3_u54 k3_counter_add(__k3_u54 a, __k3_u54 b)
{
	unsigned long low = a.low + b.low;

	return (__k3_u54){ low, a.high + b.high + (low < a.low) };
}

static inline __k3_u54 k3_counter_sub(__k3_u54 a, __k3_u54 b)
{
	return k3_cycle_distance(a, b, CYCLECOUNTER_MASK(54));
}

static inline __k3_u54 cyclecounter_cyc2ns(const struct cyclecounter *cc,
		__k3_u54 cycles, __k3_u54 mask, __k3_u54 *frac)
{
	__k3_u54 factor = { cc->mult, 0 }, product, zero = { 0, 0 };

	/* Match the unsigned accumulator's wrap before splitting the
	 * integral and fractional parts. Both come from the same residue.
	 */
	k3_u54_mul_wrap(&cycles, &factor, &product);
	product = k3_counter_add(product, *frac);
	*frac = k3_cycle_distance(product, zero, mask);
	return k3_scaled_cycles(product, 1, cc->shift);
}

static inline void timecounter_adjtime(struct timecounter *tc, __k3_s54 delta)
{
	__k3_u54 magnitude;
	bool negative = k3_s54_magnitude(&delta, &magnitude);

	if (negative)
		tc->nsec = k3_counter_sub(tc->nsec, magnitude);
	else
		tc->nsec = k3_counter_add(tc->nsec, magnitude);
}

void timecounter_init(struct timecounter *tc, struct cyclecounter *cc, __k3_u54 start);
__k3_u54 timecounter_read(struct timecounter *tc);
__k3_u54 timecounter_cyc2time(const struct timecounter *tc, __k3_u54 stamp);
#endif
