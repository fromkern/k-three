// SPDX-License-Identifier: GPL-2.0-only
#include <linux/sched.h>
#include <linux/clocksource.h>
#include <asm/k3_sched_debug.h>

/* upstream timer rendering */

static int same(const char *a, const char *b)
{
	while (*a && *a == *b) {
		a++;
		b++;
	}
	return *a == *b;
}

int main(void)
{
	char absolute[27], relative[28];
	clock_cycle_t now = { 0, 1 };
	ktime_t expires = { -1, 1 };

	if (!same(timer_relative_ns(relative, expires, now), "-1"))
		return 1;
	if (!same(timer_relative_ns(relative, expires, (clock_cycle_t){ ULONG_MAX, 0 }), "0"))
		return 2;
	/* timer limits */
	return 42;
}
