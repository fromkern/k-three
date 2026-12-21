// SPDX-License-Identifier: GPL-2.0-only
#include <linux/clocksource.h>
#include "../../../kernel/time/timekeeping_internal.h"

/* upstream clock bounds */

int main(void)
{
	clock_cycle_t mask, now, before, limit, result, bound;
	clock_cycle_t full = { ULONG_MAX, ULONG_MAX };

	if (k3_clock_span((clock_cycle_t){ 0, 0 }) ||
	    k3_clock_span((clock_cycle_t){ 9, 0 }) ||
	    k3_clock_span((clock_cycle_t){ 1, 2 }))
		return 1;
	result = k3_tick_sum(full, 1);
	if (result.low || result.high)
		return 2;
	result = k3_tick_sum((clock_cycle_t){ ULONG_MAX, 12 }, 8);
	if (result.low != 7 || result.high != 13)
		return 3;
	/* clocksource oracle */
	return 42;
}
