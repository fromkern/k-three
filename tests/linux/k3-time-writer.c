// SPDX-License-Identifier: GPL-2.0-only
#include <linux/timekeeper_internal.h>
#include <linux/sched.h>
#include <linux/timex.h>
#include <asm/k3_clock_delta.h>

/* upstream writer */

static struct clocksource slow, fast;
static struct timekeeper tk;

int main(void)
{
	struct timespec64 start = { { -2, 0 }, 999999999 };
	struct timespec64 delta = { { 1, 0 }, 6 };
	struct timespec64 stamp;

	slow.read = jiffies_read;
	slow.mask = (clock_cycle_t){ ULONG_MAX, 0 };
	slow.mult = 6;
	slow.shift = 0;
	tk_setup_internals(&tk, &slow);
	if (tk.cycle_interval.low != 1666667 || tk.cycle_interval.high ||
	    tk.xtime_remainder.low != -2 || tk.xtime_remainder.high ||
	    tk.tkr_raw.cycle_last.low != jiffies || tk.tkr_mono.cycle_last.low != jiffies)
		return 1;
	tk_set_xtime(&tk, &start);
	tk.tkr_raw.xtime_nsec = (clock_cycle_t){ 2000000007UL, 0 };
	fast.read = jiffies_read;
	fast.mask = slow.mask;
	fast.mult = 19;
	fast.shift = 27;
	tk_setup_internals(&tk, &fast);
	if (tk.tkr_mono.xtime_nsec.low || tk.tkr_mono.xtime_nsec.high != 999999999 ||
	    tk.ntp_tick.low || tk.ntp_tick.high != 2430000000UL || tk.ntp_error_shift != 5)
		return 2;
	/* Keep the sub-nanosecond remainder across normalization. */
	tk.tkr_mono.xtime_nsec.low = ULONG_MAX;
	tk_xtime_add(&tk, &delta);
	stamp = tk_xtime(&tk);
	if (stamp.tv_sec.low || stamp.tv_sec.high || stamp.tv_nsec != 5 ||
	    tk.coarse_nsec != 5 || tk.tkr_mono.xtime_nsec.low != ULONG_MAX)
		return 3;
	if (tk.raw_sec.low != 2 || tk.raw_sec.high || tk.tkr_raw.xtime_nsec.high != 7)
		return 4;
	tk_setup_internals(&tk, &slow);
	if (tk.tkr_mono.xtime_nsec.low != 5 || tk.tkr_mono.xtime_nsec.high ||
	    tk.tkr_raw.xtime_nsec.low != 7 || tk.tkr_raw.xtime_nsec.high ||
	    tk.cs_was_changed_seq != 3)
		return 5;
	return 42;
}
