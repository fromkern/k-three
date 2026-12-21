// SPDX-License-Identifier: GPL-2.0-or-later
#include <linux/timecounter.h>

static __k3_u54 sample;
static __k3_u54 read_sample(struct cyclecounter *cc)
{
	(void)cc;
	return sample;
}

static int check(unsigned int width, unsigned int shift, unsigned int mult,
		 __k3_u54 before, __k3_u54 after, __k3_u54 stamp, __k3_u54 start,
		 __k3_u54 expected, __k3_u54 fraction, __k3_u54 converted)
{
	struct cyclecounter cc;
	struct timecounter tc;
	__k3_u54 value;

	cc.read = read_sample;
	cc.mult = mult;
	cc.shift = shift;
	cc.mask = CYCLECOUNTER_MASK(width);
	sample = before;
	timecounter_init(&tc, &cc, start);
	sample = after;
	value = timecounter_read(&tc);
	if (value.low != expected.low || value.high != expected.high)
		return 1;
	value = timecounter_cyc2time(&tc, stamp);
	if (value.low != converted.low || value.high != converted.high)
		return 2;
	if (tc.frac.low != fraction.low || tc.frac.high != fraction.high ||
	    tc.cycle_last.low != after.low || tc.cycle_last.high != after.high ||
	    tc.nsec.low != expected.low || tc.nsec.high != expected.high)
		return 3;
	timecounter_adjtime(&tc, (__k3_s54){ -1, -1 });
	timecounter_adjtime(&tc, (__k3_s54){ 1, 1 });
	return tc.nsec.low != expected.low || tc.nsec.high != expected.high;
}

static const struct counter_case {
	unsigned int width, shift, mult;
	__k3_u54 before, after, stamp, start, expected, fraction, converted;
} vectors[] = {
	/* timecounter vectors */
};

int main(void)
{
	for (int i = 0; i < sizeof(vectors) / sizeof(vectors[0]); ++i) {
		const struct counter_case *v = &vectors[i];

		if (check(v->width, v->shift, v->mult, v->before, v->after,
			  v->stamp, v->start, v->expected, v->fraction, v->converted))
			return i + 1;
	}
	return 42;
}
