/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_SCHED_AVG_H
#define K3_SCHED_AVG_H
#include <asm/k3_div54.h>

static inline __k3_u54 k3_rq_sub(__k3_u54 a, __k3_u54 b)
{
    a.high -= b.high + (a.low < b.low);
    a.low -= b.low;
    return a;
}

/* Interpret the modular difference as a balanced signed T54 value.
 * Divide its magnitude for truncation towards zero, including negative
 * corrections that cross a cell boundary. */
static inline void k3_update_avg(__k3_u54 *avg, __k3_u54 sample)
{
    __k3_u54 diff = k3_rq_sub(sample, *avg);
    const __k3_u54 zero = {};
    unsigned long half = 3812798742493UL;
    _Bool negative = diff.high > half || (diff.high == half && diff.low > half);
    if (negative)
        diff = k3_rq_sub(zero, diff);
    k3_u54_div_word(&diff, 8);
    if (!negative)
        diff = k3_rq_sub(zero, diff);
    *avg = k3_rq_sub(*avg, diff);
}

/* Linux cgroup weights use the fixed 100:1024 conversion ratio.
 * Input to from_cgroup is constrained to [1,10000] by cgroupfs. */
static inline unsigned long k3_weight_from_cgroup(unsigned long weight)
{
    return (weight * 1024 + 50) / 100;
}
static inline unsigned long k3_weight_to_cgroup(unsigned long weight)
{
    if (weight >= 102400)
        return 10000;
    unsigned long scaled = (weight * 100 + 512) / 1024;
    return scaled ? scaled : 1;
}
#endif
