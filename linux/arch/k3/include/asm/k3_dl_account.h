/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_DL_ACCOUNT_H
#define K3_DL_ACCOUNT_H
#include <asm/k3_cputime.h>
#include <asm/k3_pelt.h>
#include <asm/k3_hrtimer.h>

/* Bandwidth is unsigned, unlike a difference between wrapping clocks. */
static inline bool k3_bw_less(__k3_u54 a, __k3_u54 b)
{
    return a.high < b.high || (a.high == b.high && a.low < b.low);
}

static inline bool k3_bw_exceeded(__k3_u54 limit, unsigned long capacity,
                                  __k3_u54 total, __k3_u54 old, __k3_u54 next)
{
    if (limit.low == ULONG_MAX && limit.high == ULONG_MAX)
        return false;
    __k3_u54 allowed = k3_pelt_ratio(limit, capacity, SCHED_CAPACITY_SCALE);
    __k3_u54 used = k3_rq_sub(total, old);
    return k3_bw_less(allowed, k3_pelt_add(used, next));
}

/* Use a full product, truncate signed division toward zero, and only
 * interpret the clock difference as signed after subtracting now. */
static inline __k3_s54 k3_dl_zero_lag(__k3_u54 deadline, __k3_u54 now,
                                      __k3_s54 remaining, __k3_u54 period,
                                      __k3_u54 budget)
{
    __k3_u54 magnitude, scaled, delta = k3_rq_sub(deadline, now);
    int negative = k3_s54_magnitude(&remaining, &magnitude);
    if (!k3_u54_muldiv(&magnitude, &period, &budget, &scaled))
        __builtin_trap();
    if (negative)
        return k3_hrtimer_from_ns(k3_pelt_add(delta, scaled));
    return k3_hrtimer_from_ns(k3_rq_sub(delta, scaled));
}

static inline int k3_dl_sign(__k3_s54 value)
{
    __k3_s54 zero = {};
    return k3_s54_compare(&value, &zero);
}

/* Linux drops sub-1024 ns fractions independently on each side of
 * the CBS inequality. A negative runtime rounds toward minus infinity. */
static inline __k3_u54 k3_dl_quantize(__k3_u54 value)
{
    k3_u54_div_word(&value, 1024);
    return value;
}

static inline bool k3_dl_overflow_test(__k3_u54 relative, __k3_s54 remaining,
                                       __k3_u54 until, __k3_u54 budget)
{
    __k3_u54 a = k3_dl_quantize(relative), b, c = k3_dl_quantize(until);
    __k3_u54 d = k3_dl_quantize(budget), left, right;
    int negative = k3_s54_magnitude(&remaining, &b);
    unsigned long rem = k3_u54_div_word(&b, 1024);
    if (negative)
        b = k3_rq_sub((__k3_u54){}, k3_pelt_add(b, (__k3_u54){rem != 0, 0}));
    k3_u54_mul_wrap(&a, &b, &left);
    k3_u54_mul_wrap(&c, &d, &right);
    return k3_deadline_before(&right, &left);
}
#endif
