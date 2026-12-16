/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_NATIVE_CLOCKSOURCE_H
#define K3_NATIVE_CLOCKSOURCE_H

#include <asm/k3_math54.h>

/* Scheduler sysctls are signed microseconds. Negative runtime is
 * unlimited, represented by the largest natural two-cell value. */
static inline __k3_u54 k3_rt_runtime_ns(int usec)
{
    if (usec < 0)
        return (__k3_u54){ 0UL - 1UL, 0UL - 1UL };
    __k3_u54 input = { (unsigned long)usec, 0 };
    __k3_u54 factor = { 1000, 0 };
    __k3_u54 output;
    k3_u54_mul_wrap(&input, &factor, &output);
    return output;
}

/* The fixed-point denominator is 3^shift. If the multiplier fits a
 * natural cell, the numerator fits two cells even after rounding.
 * Reject invalid divisors or scales before committing the result. */
static inline bool k3_clock_ratio(unsigned long from, unsigned long divisor,
                                  unsigned long shift, bool nearest,
                                  unsigned long *out)
{
    __k3_u54 scale = { 0, 0 };
    __k3_u54 value = { from, 0 };
    __k3_u54 bias = { 0, 0 };
    __k3_u54 result;

    if (!divisor || shift >= 54)
        return false;
    if (shift < 27)
        scale.low = 1UL << shift;
    else
        scale.high = 1UL << (shift - 27);
    if (nearest)
        bias.low = divisor / 2;
    if (!k3_u54_muladd_shr(&value, &scale, &bias, 0, &result))
        return false;
    k3_u54_div_word(&result, divisor);
    if (result.high)
        return false;
    *out = result.low;
    return true;
}

static inline unsigned int clocksource_freq2mult(unsigned int freq,
                                                  unsigned int shift,
                                                  unsigned long from)
{
    unsigned long mult;
    if (!k3_clock_ratio(from, freq, shift, true, &mult))
        __builtin_trap();
    return mult;
}

/* Native shifts on a balanced scalar round to nearest. Retain the
 * 108-trit intermediate and truncate fractional nanoseconds instead. */
static inline __k3_s54 clocksource_cyc2ns(__k3_u54 cycles, unsigned int mult,
                                          unsigned int shift)
{
    __k3_u54 factor = { mult, 0 };
    __k3_u54 zero = { 0, 0 };
    __k3_u54 nsec;
    __k3_s54 result;
    if (!k3_u54_muladd_shr(&cycles, &factor, &zero, shift, &nsec))
        __builtin_trap();
    k3_s54_from_magnitude(&nsec, 0, &result);
    return result;
}

#endif
