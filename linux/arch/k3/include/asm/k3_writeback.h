/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_WRITEBACK_H
#define K3_WRITEBACK_H
#include <asm/k3_math54.h>

#define K3_WB_UNIT (1UL << 10)

/* Preserve the numerical odd divisor used by Linux's feedback law.
 * The largest natural T27 word is even, so widen before incrementing. */
static inline unsigned long k3_wb_scale(unsigned long value, unsigned long factor,
                                        unsigned long divisor, _Bool odd)
{
    __k3_u54 a = { value, 0 }, b = { factor, 0 }, d = { divisor, 0 }, q;
    if (odd && divisor % 2UL == 0) {
        d.low = divisor + 1UL;
        d.high = d.low == 0;
    }
    if (!k3_u54_muldiv(&a, &b, &d, &q) || q.high)
        __builtin_trap();
    return q.low;
}

static inline unsigned long k3_wb_position(unsigned long setpoint,
                                             unsigned long dirty, unsigned long limit)
{
    _Bool above = dirty > setpoint;
    unsigned long distance = above ? dirty - setpoint : setpoint - dirty;
    unsigned long span = limit - setpoint;
    unsigned long x, cube;

    /* Saturate before scaling. Equality with an even span is still
     * inside the odd denominator. The two products are below 3^20. */
    if (distance > span || (distance == span && span % 2UL))
        return above ? 0 : 2 * K3_WB_UNIT;
    x = k3_wb_scale(distance, K3_WB_UNIT, span, 1);
    cube = (x * x / K3_WB_UNIT) * x;
    /* Initial division truncates toward zero. The final signed shift
     * rounds down, so round the negative correction's magnitude up. */
    if (above)
        return K3_WB_UNIT - (cube + K3_WB_UNIT - 1) / K3_WB_UNIT;
    return K3_WB_UNIT + cube / K3_WB_UNIT;
}

/* Keep both remainders until the final division. */
static inline unsigned long k3_wb_average(unsigned long written, unsigned long hz,
                                          unsigned long old, unsigned long remaining,
                                          unsigned long period)
{
    __k3_u54 a = { written, 0 }, b = { hz, 0 }, c = { old, 0 };
    __k3_u54 d = { remaining, 0 }, sum = { 0, 0 };
    if (!k3_u54_muladd_shr(&a, &b, &sum, 0, &sum) ||
        !k3_u54_muladd_shr(&c, &d, &sum, 0, &sum))
        __builtin_trap();
    k3_u54_div_word(&sum, period);
    if (sum.high)
        __builtin_trap();
    return sum.low;
}

/* Largest power of two whose square does not exceed the page gap. */
static inline unsigned long k3_wb_poll(unsigned long gap)
{
    unsigned long interval = 1;
    while (gap >= 4) {
        gap /= 4;
        interval *= 2;
    }
    return interval;
}

/* bdi_lock serializes ID allocation and the rbtree keyed by this ID. */
static inline __k3_u54 k3_bdi_next_id(__k3_u54 *cursor)
{
    cursor->low++;
    if (!cursor->low)
        cursor->high++;
    return *cursor;
}

static inline int k3_bdi_compare(__k3_u54 a, __k3_u54 b)
{
    if (a.high != b.high)
        return a.high < b.high ? -1 : 1;
    if (a.low != b.low)
        return a.low < b.low ? -1 : 1;
    return 0;
}
#endif
