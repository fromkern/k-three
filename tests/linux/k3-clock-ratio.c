// SPDX-License-Identifier: GPL-2.0-only
#include <linux/clocksource.h>
#include <linux/jiffies.h>
#include "../../../kernel/time/timekeeping.h"
#include "../../../kernel/time/tick-internal.h"

/* upstream tick counters */

int main(void)
{
	clock_factor_t mult, shift;
	clock_cycle_t now = get_jiffies_64();
	if (now.high || now.low != ULONG_MAX - 29999UL)
		return 1;
	raw_spin_lock(&jiffies_lock);
	write_seqcount_begin(&jiffies_seq);
	jiffies_64 = (clock_cycle_t){ 7, 3 };
	write_seqcount_end(&jiffies_seq);
	raw_spin_unlock(&jiffies_lock);
	now = get_jiffies_64();
	if (now.high != 3 || now.low != 7 || jiffies != 7)
		return 2;
	/* scale oracle */
	return 42;
}
