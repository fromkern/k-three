/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_EEVDF_H
#define K3_EEVDF_H
#include <asm/k3_pelt.h>
#include <asm/k3_hrtimer.h>

/* Virtual clocks are residues. Weighted differences are signed balanced
 * values, including across the wrap of the low cell or the whole clock. */
static inline __k3_s54 k3_weighted_key(__k3_u54 clock, __k3_u54 origin,
                                      __k3_u54 weight)
{
    __k3_u54 distance = k3_rq_sub(clock, origin), product;
    k3_u54_mul_wrap(&distance, &weight, &product);
    return k3_hrtimer_from_ns(product);
}

static inline __k3_s54 k3_weighted_sum(__k3_s54 sum, __k3_s54 term, bool remove)
{
    __k3_u54 a = k3_ktime_unsigned_ns(sum), b = k3_ktime_unsigned_ns(term);
    if (remove)
        return k3_hrtimer_from_ns(k3_rq_sub(a, b));
    return k3_hrtimer_from_ns(k3_pelt_add(a, b));
}

/* Left bias is essential for eligibility. Round a negative quotient down
 * using its remainder, without underflow at the minimum signed value. */
static inline __k3_u54 k3_vruntime_floor(__k3_s54 sum, __k3_u54 load)
{
    __k3_u54 mag, q, rem, one = {1, 0}, zero = {};
    int negative = k3_s54_magnitude(&sum, &mag);
    k3_u54_divmod(&mag, &load, &q, &rem);
    if (!negative)
        return q;
    if (rem.low || rem.high)
        q = k3_pelt_add(q, one);
    return k3_rq_sub(zero, q);
}

static inline __k3_s54 k3_clamp_lag(__k3_u54 average, __k3_u54 clock, __k3_u54 limit)
{
    __k3_s54 lag = k3_hrtimer_from_ns(k3_rq_sub(average, clock));
    __k3_u54 mag;
    int negative = k3_s54_magnitude(&lag, &mag);
    if (mag.high > limit.high || (mag.high == limit.high && mag.low > limit.low))
        k3_s54_from_magnitude(&limit, negative, &lag);
    return lag;
}

/* Relative deadlines and lag may be negative. Divide the magnitude so
 * reweighting truncates toward zero, unlike the average above. */
static inline __k3_s54 k3_reweight_lag(__k3_s54 lag, unsigned long old, unsigned long weight)
{
    __k3_u54 mag;
    int negative = k3_s54_magnitude(&lag, &mag);
    mag = k3_pelt_ratio(mag, old, weight);
    k3_s54_from_magnitude(&mag, negative, &lag);
    return lag;
}

static inline __k3_u54 k3_reweight_offset(__k3_u54 relative, unsigned long old,
                                         unsigned long weight)
{
    return k3_ktime_unsigned_ns(k3_reweight_lag(k3_hrtimer_from_ns(relative), old, weight));
}

static inline __k3_u54 k3_pelt_remove(__k3_u54 sum, __k3_u54 removed,
                                      unsigned long average, unsigned long divider)
{
    __k3_u54 word = {average, 0};
    __k3_u54 floor = k3_pelt_ratio(word, divider, 1);
    if (sum.high < removed.high || (sum.high == removed.high && sum.low < removed.low))
        return floor;
    sum = k3_rq_sub(sum, removed);
    if (sum.high < floor.high || (sum.high == floor.high && sum.low < floor.low))
        return floor;
    return sum;
}
#endif
