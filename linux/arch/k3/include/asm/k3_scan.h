/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_SCAN_H
#define K3_SCAN_H
#include <asm/k3_math54.h>

/* Linux biases each cost by the combined cost, then adds one before
 * division. A weight is bounded by three times the input preference. */
static inline unsigned long k3_scan_weight(unsigned long cost, unsigned long other,
                                            unsigned int preference)
{
    __k3_u54 a = { cost, 0 }, b = { other, 0 }, one = { 1, 0 };
    __k3_u54 weight = { preference, 0 }, sum, divisor, total, q;
    if (!k3_u54_add(&a, &b, &sum) ||
        !k3_u54_add(&sum, &a, &divisor) ||
        !k3_u54_add(&divisor, &one, &divisor) ||
        !k3_u54_add(&sum, &sum, &total) ||
        !k3_u54_add(&total, &sum, &total) ||
        !k3_u54_add(&total, &one, &total) ||
        !k3_u54_muldiv(&total, &weight, &divisor, &q) || q.high)
        __builtin_trap();
    return q.low;
}

static inline unsigned long k3_scan_scale(unsigned long scan, unsigned long weight,
                                            unsigned long total, _Bool round_up)
{
    __k3_u54 n = { scan, 0 }, factor = { weight, 0 }, zero = { 0, 0 };
    __k3_u54 d = { total, 0 }, product, q;
    if (!k3_u54_muladd_shr(&n, &factor, &zero, 0, &product))
        __builtin_trap();
    k3_u54_div_round(&product, &d, round_up ? K3_DIV_UP : K3_DIV_DOWN, &q);
    if (q.high)
        __builtin_trap();
    return q.low;
}
#endif
