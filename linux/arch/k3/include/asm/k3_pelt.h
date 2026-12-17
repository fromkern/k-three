/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_PELT_H
#define K3_PELT_H
#include <asm/k3_sched_avg.h>
#include <asm/k3_math54.h>

static inline __k3_u54 k3_pelt_add(__k3_u54 a, __k3_u54 b)
{
    __k3_u54 zero = {};
    return k3_rq_sub(a, k3_rq_sub(zero, b));
}

static inline __k3_u54 k3_pelt_ratio(__k3_u54 value, unsigned long factor,
                                     unsigned long denominator)
{
    __k3_u54 multiplier = { factor, 0 }, divisor = { denominator, 0 }, result;
    if (!k3_u54_muldiv(&value, &multiplier, &divisor, &result))
        __builtin_trap();
    return result;
}

/* Preserve both truncations in decay_load. The published coefficients
 * are numerators with denominator 4294967296. No trit shift represents
 * a half-life. Split up to 63 halvings into at most two word divisions.
 */
static inline __k3_u54 k3_pelt_decay(__k3_u54 value, unsigned int periods,
                                     const unsigned long *weights)
{
    __k3_u54 zero = {};
    unsigned long divisor = 1;
    if (periods > 32 * 63)
        return zero;
    unsigned int halves = periods / 32;
    if (halves >= 32) {
        k3_u54_div_word(&value, 4294967296UL);
        halves -= 32;
    }
    for (unsigned int i = 0; i < halves; ++i)
        divisor *= 2;
    if (divisor != 1)
        k3_u54_div_word(&value, divisor);
    return k3_pelt_ratio(value, weights[periods % 32], 4294967296UL);
}

static inline unsigned long k3_pelt_word(__k3_u54 value)
{
    if (value.high)
        __builtin_trap();
    return value.low;
}

/* Advance only whole 1024 ns ticks, retaining the phase for the next
 * sample. A negative modular difference rebases the scheduler clock. */
static inline __k3_u54 k3_pelt_ticks(__k3_u54 now, __k3_u54 *last)
{
    __k3_u54 delta = k3_rq_sub(now, *last), remainder = {};
    unsigned long half = 3812798742493UL;
    if (delta.high > half || (delta.high == half && delta.low > half)) {
        *last = now;
        return remainder;
    }
    remainder.low = k3_u54_div_word(&delta, 1024);
    *last = k3_rq_sub(now, remainder);
    return delta;
}
#endif
