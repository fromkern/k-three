// SPDX-License-Identifier: GPL-2.0-only
#include <linux/timerqueue.h>
#include <asm/k3_ktime.h>

/* upstream ordering */

static struct timerqueue_node early, late;

int main(void)
{
	early.expires.low = 3812798742493;
	early.expires.high = -1;
	late.expires.low = -3812798742493;
	late.expires.high = 0;
	if (!__timerqueue_less(&early.node, &late.node) ||
	    __timerqueue_less(&late.node, &early.node))
		return -1;
	late.expires = early.expires;
	if (__timerqueue_less(&early.node, &late.node))
		return -2;
	return 42;
}
