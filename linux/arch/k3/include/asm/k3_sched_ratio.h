/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_SCHED_RATIO_H
#define K3_SCHED_RATIO_H

#include <asm/k3_math54.h>

static inline __k3_u54 to_ratio(__k3_u54 period, __k3_u54 runtime)
{
    __k3_u54 unit = { BW_UNIT, 0 }, ratio = {};
    if (runtime.low == ULONG_MAX && runtime.high == ULONG_MAX)
        return unit;
    if (!period.low && !period.high)
        return ratio;
    if (!k3_u54_muldiv(&runtime, &unit, &period, &ratio))
        __builtin_trap();
    return ratio;
}

/* The upstream nice table uses reciprocal numerators over 4294967296.
 * Preserve its two normalizations and final floor. The products use
 * native limbs, including when weight * inv_weight exceeds one cell. */
static inline __k3_u54 k3_fair_delta(__k3_u54 delta, unsigned long weight,
                                     struct load_weight *lw)
{
    unsigned long divisor = 4294967296UL;
    unsigned long w = scale_load_down(lw->weight);
    unsigned long factor = scale_load_down(weight);
    __k3_u54 numerator, inverse, product, denominator, result;

    if (!lw->inv_weight)
        lw->inv_weight = !w ? 4294967295UL :
                         w >= 4294967295UL ? 1 : 4294967295UL / w;
    while (factor >= 4294967296UL) {
        factor /= 2;
        divisor /= 2;
    }
    numerator.low = factor;
    numerator.high = 0;
    inverse.low = lw->inv_weight;
    inverse.high = 0;
    k3_u54_mul_wrap(&numerator, &inverse, &product);
    while (product.high || product.low >= 4294967296UL) {
        if (divisor <= 1)
            __builtin_trap();
        k3_u54_div_word(&product, 2);
        divisor /= 2;
    }
    denominator.low = divisor;
    denominator.high = 0;
    if (!k3_u54_muldiv(&delta, &product, &denominator, &result))
        __builtin_trap();
    return result;
}
#endif
