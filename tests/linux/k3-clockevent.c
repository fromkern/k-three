// SPDX-License-Identifier: GPL-2.0-only
#include <linux/sched.h>
#include <linux/clockchips.h>
#include <linux/hrtimer.h>
#include <asm/k3_clockevent.h>
#include <asm/k3_tick.h>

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
	/* Run the real instruction timer under local IRQ exclusion. It must
	 * latch an edge while masked and clear it on shutdown. */
	unsigned long flags = arch_local_irq_save();
	if (k3_tick_start(0) != -EINVAL ||
	    k3_tick_start(3812798742494UL) != -EINVAL)
		return 41;
	if (k3_tick_start(CONFIG_K3_INSTRUCTIONS_PER_TICK) ||
	    k3_ioread_word(K3_TIMER_INTERVAL) != CONFIG_K3_INSTRUCTIONS_PER_TICK)
		return 43;
	if (k3_tick_start(729))
		return 44;
	int active = 0;
	for (int i = 0; i < 729; i++) {
		if (k3_ioread_word(K3_TIMER_CONTROL) == 9) {
			active = 1;
			break;
		}
	}
	if (!active || k3_tick_stop() || k3_ioread_word(K3_TIMER_CONTROL))
		return 45;
	arch_local_irq_restore(flags);
	/* clockevent oracle */
	return 42;
}
