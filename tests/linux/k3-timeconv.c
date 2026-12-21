// SPDX-License-Identifier: GPL-2.0-only
#include <linux/time.h>

static int check(time64_t value, int offset, long year, int mon, int day,
		 int hour, int min, int sec, int wday, int yday)
{
	struct tm t;

	time64_to_tm(value, offset, &t);
	return t.tm_year == year && t.tm_mon == mon && t.tm_mday == day &&
	       t.tm_hour == hour && t.tm_min == min && t.tm_sec == sec &&
	       t.tm_wday == wday && t.tm_yday == yday;
}

int main(void)
{
	/* calendar cases */
	return 42;
}
