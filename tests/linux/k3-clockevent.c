// SPDX-License-Identifier: GPL-2.0-only
#include <linux/sched.h>
#include <linux/clockchips.h>
#include <linux/hrtimer.h>
#include <asm/k3_clockevent.h>

/* upstream tick advance */

int main(void)
{
	ktime_t period = { LONG_MAX, 0 };
	unsigned long result = 73;
	__k3_u54 too_many = { 0, 1 };
	__k3_u54 ns;

	period = k3_tick_advance(period);
	if (period.low != -LONG_MAX + TICK_NSEC - 1 || period.high != 1)
		return 1;
	period = k3_tick_advance((ktime_t)K3_TIME_MAX_INIT);
	if (period.low != -LONG_MAX + TICK_NSEC - 1 || period.high != -LONG_MAX)
		return 2;
	if (k3_cev_ticks(too_many, 1, 0, &result) || result != 73)
		return 3;
	/* clockevent oracle */
	return 42;
}
