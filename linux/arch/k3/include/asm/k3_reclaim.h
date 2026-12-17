/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_RECLAIM_H
#define K3_RECLAIM_H
#include <asm/k3_math54.h>
#include <vdso/limits.h>

/* Reclaim priority is a ternary shift. Keep the cost weight (4/seeks)
 * and the separate no-I/O half-scan policy independent of the radix. */
static inline __k3_u54 k3_slab_delta(unsigned long count, unsigned int priority,
                                     unsigned int seeks)
{
    __k3_u54 delta = { count / 2, 0 };
    if (seeks) {
        __k3_u54 scaled = { priority >= 27 ? 0 : count >> priority, 0 };
        __k3_u54 weight = { 4, 0 }, divisor = { seeks, 0 };
        if (!k3_u54_muldiv(&scaled, &weight, &divisor, &delta))
            __builtin_trap();
    }
    return delta;
}

/* Clamp only after subtracting completed scans. Count and deferred work
 * are nonnegative, the result must fit the signed atomic_long counter. */
static inline long k3_slab_budget(unsigned long count, unsigned long deferred,
                                 const __k3_u54 *delta, unsigned long scanned)
{
    __k3_u54 total = { deferred, 0 };
    unsigned long cap = count > LONG_MAX / 2 ? LONG_MAX : count * 2;
    if (!k3_u54_add(&total, delta, &total))
        __builtin_trap();
    if (!total.high && total.low < scanned)
        return 0;
    if (total.low < scanned)
        total.high--;
    total.low -= scanned;
    return total.high || total.low > cap ? (long)cap : (long)total.low;
}
#endif
