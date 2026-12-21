// SPDX-License-Identifier: GPL-2.0-only
#include <linux/timekeeper_internal.h>
#include <linux/sched.h>
#include <asm/k3_hrtimer.h>
#include <asm/k3_clock_delta.h>

/* upstream clock correlation */

static struct system_time_snapshot history;
static struct system_device_crosststamp stamp;

int main(void)
{
	clock_cycle_t zero = { 0, 0 }, one = { 1, 0 }, full = { ULONG_MAX, ULONG_MAX };
	clock_cycle_t n = full, quarter = { 1, 1 }, total = { 4, 4 };

	if (!timestamp_in_interval(full, one, zero) ||
	    !timestamp_in_interval(one, full, full) || timestamp_in_interval(one, full, zero))
		return 1;
	if (scale64_check_overflow(full, one, &n) != -EOVERFLOW ||
	    n.low != ULONG_MAX || n.high != ULONG_MAX)
		return 2;
	if (scale64_check_overflow(one, zero, &n) != -EINVAL ||
	    !convert_clock(&n, 2, 3) || n.low != ULONG_MAX || n.high != 5083731656657UL)
		return 3;
	history.raw = (ktime_t){ -40, 1 };
	history.real = (ktime_t){ -100, 0 };
	stamp.sys_monoraw = (ktime_t){ 40, 1 };
	stamp.sys_realtime = (ktime_t){ 300, 0 };
	if (adjust_historical_crosststamp(&history, quarter, total, false, &stamp) ||
	    stamp.sys_monoraw.low != 20 || stamp.sys_monoraw.high != 1 ||
	    stamp.sys_realtime.low != 200 || stamp.sys_realtime.high)
		return 4;
	tk_core.timekeeper.tkr_mono.mult = 4;
	tk_core.timekeeper.tkr_raw.mult = 3;
	if (adjust_historical_crosststamp(&history, (clock_cycle_t){ 3, 3 }, total, true, &stamp) ||
	    stamp.sys_monoraw.low != -25 || stamp.sys_monoraw.high != 1 ||
	    stamp.sys_realtime.low != -80 || stamp.sys_realtime.high)
		return 5;
	tk_core.timekeeper.tkr_mono.shift = 27;
	tk_core.timekeeper.tkr_mono.xtime_nsec = (clock_cycle_t){ 1, 1 };
	n = one;
	if (convert_ns_to_cs(&n))
		return 6;
	n.low = 5;
	if (!convert_ns_to_cs(&n) || n.low != ULONG_MAX || n.high)
		return 7;
	return 42;
}
