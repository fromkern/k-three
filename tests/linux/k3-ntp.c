// SPDX-License-Identifier: GPL-2.0-only
#include <linux/timekeeper_internal.h>
#include <linux/sched.h>
#include <linux/timex.h>
#include <asm/k3_clock_delta.h>

/* upstream NTP */

int main(void)
{
	struct ntp_data *data = &tk_ntp_data[TIMEKEEPER_CORE];
	time64_t value, elapsed;
	clock_cycle_t tick;

	if (!k3_ntp_valid_flags(STA_PLL | STA_NANO) ||
	    k3_ntp_valid_flags(2) || k3_ntp_valid_flags(1UL << 16))
		return 1;
	ntp_clear(TIMEKEEPER_CORE);
	tick = ntp_tick_length(TIMEKEEPER_CORE);
	if (tick.low || tick.high != 2430000000UL || data->time_status != STA_UNSYNC)
		return 2;
	data->time_freq = ntp_scaled(-500000);
	ntp_update_frequency(data);
	tick = ntp_tick_length(TIMEKEEPER_CORE);
	if (tick.low || tick.high != 2428785000UL)
		return 3;
	value = ntp_export_ratio(data->time_freq, 65536, 243000);
	if (value.low != -32768000 || value.high)
		return 4;
	value = ntp_pll_delta(ntp_scaled(1024), (time64_t){ 57, 0 }, 8);
	if (value.low || value.high != 32 * 243)
		return 5;
	value = ntp_pll_delta(ntp_scaled(-1024), (time64_t){ -16, 0 }, 8);
	if (value.low || value.high != 64 * 243)
		return 6;
	elapsed = (time64_t){ 86398, 0 };
	value = ntp_leap_boundary(elapsed, 0);
	if (value.low != 86400 || value.high)
		return 7;
	value = ntp_leap_boundary(elapsed, 1);
	if (value.low != 86399 || value.high)
		return 8;
	data->time_state = TIME_INS;
	data->time_status = STA_INS;
	data->ntp_next_leap_sec = (time64_t){ 7, 0 };
	value = ntp_get_next_leap(TIMEKEEPER_CORE);
	if (value.high || value.low != 7000000000L)
		return 9;
	return 42;
}
