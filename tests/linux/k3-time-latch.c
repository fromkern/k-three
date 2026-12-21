// SPDX-License-Identifier: GPL-2.0-only
#include <linux/timekeeper_internal.h>
#include <linux/sched.h>
#include <asm/k3_hrtimer.h>
#include "../../../kernel/time/timekeeping_internal.h"

/* upstream fast clocks */

static struct clocksource counter;
static struct timekeeper tk;
static struct tk_fast latch;

int main(void)
{
	clock_cycle_t ns;

	counter.read = jiffies_read;
	counter.max_cycles = (clock_cycle_t){ 3, 0 };
	counter.max_raw_delta = (clock_cycle_t){ 20, 0 };
	tk.tkr_mono.clock = &counter;
	tk.tkr_mono.mask = (clock_cycle_t){ ULONG_MAX, 0 };
	tk.tkr_mono.mult = 7;
	tk.tkr_mono.shift = 1;
	tk.tkr_mono.cycle_last = (clock_cycle_t){ jiffies - 8, 0 };
	tk.tkr_mono.xtime_nsec = (clock_cycle_t){ 2999999999UL, 0 };
	tk.tkr_raw = tk.tkr_mono;
	tk.tkr_raw.mult = 3;
	timekeeping_forward_now(&tk);
	if (tk.xtime_sec.low != 1 || tk.xtime_sec.high || tk.coarse_nsec != 18 ||
	    tk.tkr_mono.xtime_nsec.low != 55 || tk.tkr_raw.xtime_nsec.low != 23 ||
	    tk.raw_sec.low != 1 || tk.tkr_raw.cycle_last.low != jiffies)
		return 1;
	tk.wall_to_monotonic.tv_sec.low = -1;
	tk.wall_to_monotonic.tv_nsec = 999999999;
	tk_update_ktime_data(&tk);
	if (tk.ktime_sec.low != 1 || tk.tkr_mono.base.low != 999999999 ||
	    tk.tkr_raw.base.low != NSEC_PER_SEC)
		return 2;
	tk.tkr_mono.base_boot = (ktime_t){ -20, 4 };
	tk.tkr_mono.base_tai = (ktime_t){ 31, -2 };
	update_fast_timekeeper(&tk.tkr_mono, &latch);
	ns = tk_fast_read(&latch, TK_OFFS_BOOT);
	if (ns.low != ULONG_MAX - 1 || ns.high != 3)
		return 3;
	/* Switch readers to the other copy while modifying the inactive one. */
	write_seqcount_latch_begin(&latch.seq);
	latch.base[0].base_tai = (ktime_t){ 0, 0 };
	ns = tk_fast_read(&latch, TK_OFFS_TAI);
	if (ns.low != 49 || ns.high != ULONG_MAX - 1)
		return 4;
	write_seqcount_latch(&latch.seq);
	latch.base[1] = latch.base[0];
	write_seqcount_latch_end(&latch.seq);
	ns = tk_fast_read(&latch, TK_OFFS_TAI);
	if (ns.low != 18 || ns.high)
		return 5;
	return 42;
}
