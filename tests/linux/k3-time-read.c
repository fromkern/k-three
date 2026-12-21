// SPDX-License-Identifier: GPL-2.0-only
#include <linux/timekeeper_internal.h>
#include <asm/k3_clock_delta.h>

/* upstream timekeeping_cycles_to_ns */

static struct clocksource counter;
static struct tk_read_base base;

int main(void)
{
	clock_cycle_t result;

	base.clock = &counter;
	/* timekeeping oracle */
	return 42;
}
