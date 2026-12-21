// SPDX-License-Identifier: GPL-2.0
#include <linux/time.h>
#include <linux/rtc.h>
#include <linux/alarmtimer.h>
#include <asm/k3_hrtimer.h>

/* upstream alarm_forward */

static struct alarm alarm;
static struct rtc_device rtc;

int main(void)
{
	ktime_t interval = { 3, 0 }, now = { 0, 1 };
	hrtimer_delta_t n;
	ktime_t result;

	n = alarm_forward(&alarm, now, interval);
	if (n.high || n.low != 2541865828330UL ||
	    alarm.node.expires.high != 1 || alarm.node.expires.low != 3)
		return 1;
	n = alarm_forward(&alarm, now, interval);
	if (n.low || n.high || alarm.node.expires.low != 3)
		return 2;
	alarm.node.expires = (ktime_t){ -1, 0 };
	n = alarm_forward(&alarm, now, (ktime_t){ 1, 0 });
	if (n.high != 1 || n.low != 2 || alarm.node.expires.low != 1)
		return 3;
	alarm.node.expires = (ktime_t)K3_TIME_MAX_INIT;
	n = alarm_forward(&alarm, alarm.node.expires, interval);
	if (n.high || n.low != 1 || alarm.node.expires.low != LONG_MAX ||
	    alarm.node.expires.high != LONG_MAX)
		return 4;
	rtc.alarm_offset_max = (timeu64_t){ 2, 0 };
	result = rtc_bound_alarmtime(&rtc, (ktime_t){ 2000999999, 0 });
	if (result.low != 2000999999 || result.high)
		return 5;
	result = rtc_bound_alarmtime(&rtc, now);
	if (result.low != 2000000000 || result.high)
		return 6;
	rtc.alarm_offset_max = (timeu64_t){ ULONG_MAX, ULONG_MAX };
	result = rtc_bound_alarmtime(&rtc, now);
	if (result.low || result.high != 1)
		return 7;
	return 42;
}
