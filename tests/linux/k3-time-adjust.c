// SPDX-License-Identifier: GPL-2.0-only
#include <linux/timekeeper_internal.h>
#include <linux/sched.h>
#include <asm/k3_clock_delta.h>
#include <asm/k3_hrtimer.h>
#include <asm/k3_ntp.h>

/* upstream time adjustment */

static struct timekeeper tk;

int main(void)
{
	clock_cycle_t offset = { 3, 0 }, tick = { 300, 0 };
	__k3_s54 ppm = { -65536, 0 }, frequency;
	struct timespec64 now, delta;

	if (!k3_ntp_import_frequency(&ppm, &frequency) ||
	    frequency.low || frequency.high != -243000)
		return 1;
	ppm = (__k3_s54)K3_TIME_MAX_INIT;
	if (k3_ntp_import_frequency(&ppm, &frequency))
		return 2;
	now = tk_elapsed((clock_cycle_t){ 1000000005, 0 });
	delta = tk_sub_time(now, (struct timespec64){ { 2, 0 }, 8 });
	if (delta.tv_sec.low != -2 || delta.tv_sec.high || delta.tv_nsec != 999999997)
		return 3;
	now = tk_add_time(delta, (struct timespec64){ { 2, 0 }, 8 });
	if (!tk_nonzero(&now) || now.tv_sec.low != 1 || now.tv_sec.high || now.tv_nsec != 5)
		return 4;
	tk.cycle_interval = (clock_cycle_t){ 10, 0 };
	tk.ntp_error_shift = 1;
	tk.tkr_mono.mult = 10;
	tk.tkr_mono.xtime_nsec.low = 2;
	tk.xtime_interval.low = 100;
	tk.xtime_sec.low = 1;
	tk.ntp_tick = tick;
	if (tk_batch_shift((clock_cycle_t){ 269, 0 }, tk.cycle_interval, tick) != 2 ||
	    tk_batch_shift((clock_cycle_t){ 270, 0 }, tk.cycle_interval, tick) != 3)
		return 5;
	tk.ntp_error.low = 1;
	if (tk_adjusted_mult(&tk, tick) != 11 || !tk.ntp_err_mult)
		return 6;
	timekeeping_apply_adjustment(&tk, offset, 11);
	if (tk.tkr_mono.xtime_nsec.low != 999999999 || tk.xtime_sec.low ||
	    !tk.skip_second_overflow || tk.xtime_interval.low != 110 ||
	    tk.ntp_error.low != 10 || tk.ntp_error.high)
		return 7;
	tk_accumulate_error(&tk, 2);
	if (tk.ntp_error.low != -260 || tk.ntp_error.high || tk_adjusted_mult(&tk, tick) != 10)
		return 8;
	timekeeping_apply_adjustment(&tk, offset, 10);
	if (tk.tkr_mono.xtime_nsec.low != 1000000002 || tk.ntp_error.low != -269)
		return 9;
	tk.xtime_remainder.low = -2;
	tick.low = 354;
	if (tk_adjusted_mult(&tk, tick) != 12)
		return 10;
	return 42;
}
