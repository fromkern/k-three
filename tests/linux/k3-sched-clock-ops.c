/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/sched/clock.h>

int k3_sched_clock_ops(void);
int k3_sched_clock_ops(void)
{
    __k3_u54 value = k3_sched_clock_from_ticks(INITIAL_JIFFIES);
    if (value.low || value.high) return 1;
    value = k3_sched_clock_from_ticks(INITIAL_JIFFIES + 1);
    if (value.low != 10000000UL || value.high) return 2;
    value = k3_sched_clock_from_ticks(0);
    if (value.low != 300000000000UL || value.high) return 3;
    value = k3_sched_clock_from_ticks(INITIAL_JIFFIES + 1000000UL);
    if (value.low != 2374402515013UL || value.high != 1) return 4;
    value = k3_sched_clock_from_ticks(INITIAL_JIFFIES - 1UL);
    if (value.low != 7625587484987UL || value.high != 9999999UL) return 5;
    return 0;
}
