// SPDX-License-Identifier: GPL-2.0-only
#include <linux/timekeeper_internal.h>
#include <linux/sched.h>
#include <asm/k3_clock_delta.h>
#include <asm/k3_hrtimer.h>
#include "../../../kernel/time/timekeeping.h"

/* upstream snapshots */

static struct clocksource counter;

int main(void)
{
	struct timekeeper *tk = &tk_core.timekeeper;
	struct timespec64 ts;
	ktime_t now, real, boot, tai;
	unsigned int generation = 0;

	counter.read = jiffies_read;
	counter.max_cycles = (clock_cycle_t){ 10, 0 };
	tk->tkr_mono.clock = &counter;
	tk->tkr_mono.mask = (clock_cycle_t){ ULONG_MAX, 0 };
	tk->tkr_mono.cycle_last = (clock_cycle_t){ jiffies - 4, 0 };
	tk->tkr_mono.mult = 7;
	tk->tkr_mono.shift = 1;
	tk->tkr_mono.xtime_nsec = (clock_cycle_t){ 2, 0 };
	tk->tkr_mono.base = (ktime_t){ -12, 1 };
	tk->tkr_raw = tk->tkr_mono;
	tk->raw_sec = (time64_t){ -1, 0 };
	tk->tkr_raw.xtime_nsec = (clock_cycle_t){ 2999999987UL, 0 };
	ktime_get_raw_ts64(&ts);
	if (ts.tv_sec.low || ts.tv_sec.high || ts.tv_nsec != 5)
		return 1;

	tk->clock_was_set_seq = 7;
	tk->offs_boot = (ktime_t){ -71, 2 };
	tk->offs_real = (ktime_t){ 31, -3 };
	tk->offs_tai = (ktime_t){ 89, 4 };
	tk->next_leap_ktime = (ktime_t){ -1, 1 };
	now = ktime_get_update_offsets_now(&generation, &real, &boot, &tai);
	if (now.low != -2 || now.high != 1 || generation != 7 ||
	    real.low != 31 || real.high != -3 || boot.low != -71 ||
	    boot.high != 2 || tai.low != 89 || tai.high != 4)
		return 2;
	/* At equality the leap correction applies even with cached offsets. */
	tk->next_leap_ktime = now;
	now = ktime_get_update_offsets_now(&generation, &real, &boot, &tai);
	if (real.low != 31 - NSEC_PER_SEC || real.high != -3)
		return 3;
	return 42;
}
