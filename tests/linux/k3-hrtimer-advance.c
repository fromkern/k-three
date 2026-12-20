// SPDX-License-Identifier: GPL-2.0-only
#include <linux/sched.h>
#include <linux/hrtimer.h>
#include <asm/k3_div54.h>
#include <asm/k3_math54.h>

/* upstream advance */

static struct hrtimer timer;

int main(void)
{
	ktime_t zero = { 0 }, tick = { 10000000, 0 }, now = { 30000000, 0 };
	hrtimer_delta_t n;

	hrtimer_set_expires(&timer, zero);
	n = k3_hrtimer_advance(&timer, now, tick, now);
	if (n.low != 4 || n.high || timer.node.expires.low != 40000000 ||
	    timer._softexpires.low != 40000000)
		return -1;
	hrtimer_set_expires(&timer, zero);
	now.low = 0;
	now.high = 10000000;
	n = k3_hrtimer_advance(&timer, now, tick, now);
	if (n.high != 1 || n.low != 1 || timer.node.expires.high != 10000000 ||
	    timer.node.expires.low != 10000000)
		return -2;
	hrtimer_set_expires(&timer, zero);
	n = k3_hrtimer_advance(&timer, zero, zero, zero);
	if (n.low != 1 || n.high || timer.node.expires.low != hrtimer_resolution)
		return -3;
	hrtimer_set_expires(&timer, zero);
	now.high = 3;
	tick.high = 1;
	tick.low = 0;
	n = k3_hrtimer_advance(&timer, now, tick, now);
	if (n.low != 4 || n.high || timer.node.expires.high != 4 || timer.node.expires.low)
		return -4;
	return 42;
}
