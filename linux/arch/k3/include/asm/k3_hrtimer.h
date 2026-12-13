/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_HRTIMER_H
#define K3_HRTIMER_H

#include <asm/k3_ktime_value.h>

/* Inverse of k3_ktime_unsigned_ns(). If the low limb is represented by
 * a negative register value, carry one radix into the high limb. */
static inline ktime_t k3_hrtimer_from_ns(__k3_u54 ns)
{
    ktime_t value;
    value.low = (int)ns.low;
    value.high = (int)(ns.high + (value.low < 0));
    return value;
}

static inline ktime_t k3_hrtimer_add_safe(ktime_t left, ktime_t right)
{
    ktime_t result;
    k3_ktime_add_safe(&left, &right, &result);
    return result;
}

/* Ordinary nanosecond advances and time differences wrap at 3^54.
 * Preserve the carry out of the balanced low limb even on overflow.
 * Safe expiry updates above saturate instead. */
static inline ktime_t k3_hrtimer_sum(ktime_t a, ktime_t b, _Bool subtract)
{
    ktime_t result;
    if (!k3_s54_combine(&a, &b, subtract, 0, &result)) {
        unsigned int high = subtract ? (unsigned int)a.high - (unsigned int)b.high
                                     : (unsigned int)a.high + (unsigned int)b.high;
        a.high = 0;
        b.high = 0;
        if (!k3_s54_combine(&a, &b, subtract, 0, &result))
            __builtin_trap();
        result.high = (int)(high + (unsigned int)result.high);
    }
    return result;
}
#endif
