// SPDX-License-Identifier: GPL-2.0-only
#include <linux/sched.h>
#include <linux/timer.h>
#include <linux/jiffies.h>
#include <asm/k3_task_flags.h>
#include <asm/k3_math54.h>

/* upstream wheel */

static struct timer_list timer;

int main(void)
{
	unsigned long expiry;
	unsigned int i;
	__k3_u54 ticks = { 30000, 0 }, result;

	if (jiffies != ULONG_MAX - 29999 || jiffies_64.low != jiffies || jiffies_64.high)
		return -1;
	if (!k3_u54_add(&jiffies_64, &ticks, &result))
		return -2;
	jiffies_64 = result;
	if (jiffies || jiffies_64.high != 1)
		return -3;
	if (LVL_SIZE != 81 || LVL_CLK_DIV != 9 || LVL_DEPTH != 8 ||
	    WHEEL_TIMEOUT_CUTOFF != 382637520UL || TIMER_NEXT_MAX_DELTA < WHEEL_TIMEOUT_CUTOFF)
		return -4;

	timer.flags = TIMER_DEFERRABLE + TIMER_IRQSAFE;
	for (i = 0; i < 648; ++i) {
		timer_set_idx(&timer, i);
		if (timer_get_idx(&timer) != i || k3_timer_bits(timer.flags) != 30)
			return -5;
	}
	timer.flags = k3_timer_update(timer.flags, TIMER_DEFERRABLE, TIMER_PINNED);
	if (timer_get_idx(&timer) != 647 || k3_timer_bits(timer.flags) != 36)
		return -6;
	if (calc_wheel_index(79, 0, &expiry) != 80 || expiry != 80)
		return -7;
	if (calc_wheel_index(80, 0, &expiry) != 90 || expiry != 81)
		return -8;
	if (calc_wheel_index(720, 0, &expiry) != 171 || expiry != 729)
		return -9;
	if (calc_wheel_index(ULONG_MAX, ULONG_MAX - 1, &expiry) != 0 || expiry)
		return -10;
	if (calc_wheel_index(10, 11, &expiry) != 11 || expiry != 11)
		return -11;
	if (calc_wheel_index(78, ULONG_MAX - 1, &expiry) != 90 || expiry != 81)
		return -12;
	if (calc_wheel_index(382637520UL, 0, &expiry) != 647 || expiry != 382637520UL)
		return -13;
	return 42;
}
