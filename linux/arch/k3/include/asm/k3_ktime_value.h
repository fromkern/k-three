/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_KTIME_VALUE_H
#define K3_KTIME_VALUE_H
#include <asm/k3_ktime.h>

static inline ktime_t timespec64_to_ktime(struct timespec64 ts)
{
    ktime_t result;
    k3_timespec64_to_ns(&ts, &result);
    return result;
}
static inline struct timespec64 ktime_to_timespec64(ktime_t kt)
{
    struct timespec64 result;
    k3_ns_to_timespec64(&kt, &result);
    return result;
}
static inline __k3_s54 ktime_to_ns(ktime_t kt)
{
    return kt;
}
/* The unsigned timekeeping interfaces return the residue modulo 3^54.
 * A negative balanced low limb borrows one radix from the high limb. */
static inline __k3_u54 k3_ktime_unsigned_ns(ktime_t kt)
{
    __k3_u54 ns;
    ns.low = (unsigned int)kt.low;
    ns.high = (unsigned int)kt.high - (kt.low < 0);
    return ns;
}
static inline __k3_s54 ktime_divns(ktime_t kt, long divisor)
{
    __k3_s54 d = { divisor, 0 };
    __k3_s54 result;
    k3_ktime_divns(&kt, &d, &result);
    return result;
}
#endif
