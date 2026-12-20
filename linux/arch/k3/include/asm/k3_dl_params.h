/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_DL_PARAMS_H
#define K3_DL_PARAMS_H
#include <asm/k3_wire.h>
#include <asm/k3_math54.h>
#include <uapi/linux/sched/types.h>

/* Bits 0..6 belong to the published sched_attr. Internal schedutil
 * uses bit 28 at the boundary, but only trit 7 inside the kernel. */
#define K3_SF_RESET 1U
#define K3_SF_RECLAIM 3U
#define K3_SF_OVERRUN 9U
#define K3_SF_KEEP_POLICY 27U
#define K3_SF_KEEP_PARAMS 81U
#define K3_SF_MIN 243U
#define K3_SF_MAX 729U
#define K3_SF_SUGOV 2187U
#define K3_SF_USER 1093U
#define K3_SF_DL (K3_SF_RECLAIM + K3_SF_OVERRUN + K3_SF_SUGOV)

static inline bool k3_sf_decode(const __u64 *wire, unsigned int *out)
{
    unsigned long low, high;
    if (!k3_wire_get(wire->octets, 8, 0, 32, &low) ||
        !k3_wire_get(wire->octets, 8, 32, 32, &high) || high)
        return false;
    unsigned int flags = 0, place = 1;
    for (int i = 0; i < 7; i++) {
        if (low % 2)
            flags += place;
        low /= 2;
        place *= 3;
    }
    if (low == 2097152)
        flags += K3_SF_SUGOV;
    else if (low)
        return false;
    *out = flags;
    return true;
}

static inline unsigned int k3_sf_read(const __u64 *wire)
{
    unsigned int flags;
    if (!k3_sf_decode(wire, &flags))
        __builtin_trap();
    return flags;
}

static inline void k3_sf_write(__u64 *wire, unsigned int flags)
{
    unsigned long low = 0, place = 1;
    for (int i = 0; i < 7; i++) {
        unsigned int digit = flags % 3;
        if (digit > 1)
            __builtin_trap();
        if (digit)
            low += place;
        place *= 2;
        flags /= 3;
    }
    if (flags > 1)
        __builtin_trap();
    if (flags)
        low += 268435456;
    __u64 result = {};
    if (!k3_wire_put(result.octets, 8, 0, 32, low))
        __builtin_trap();
    *wire = result;
}

static inline bool k3_dl_value(const __u64 *wire, __k3_u54 *out)
{
    unsigned long low, high;
    if (!k3_wire_get(wire->octets, 8, 0, 32, &low) ||
        !k3_wire_get(wire->octets, 8, 32, 32, &high))
        return false;
    __k3_u54 upper = {high, 0}, radix = {4294967296UL, 0}, lower = {low, 0};
    return k3_u54_muladd_shr(&upper, &radix, &lower, 0, out);
}

static inline void k3_dl_store(__u64 *wire, __k3_u54 value)
{
    __u64 result = {};
    unsigned long low = k3_u54_div_word(&value, 4294967296UL);
    if (value.high || !k3_wire_put(result.octets, 8, 0, 32, low) ||
        !k3_wire_put(result.octets, 8, 32, 32, value.low))
        __builtin_trap();
    *wire = result;
}

static inline bool k3_dl_valid(const struct sched_attr *attr,
                               unsigned long min_us, unsigned long max_us)
{
    unsigned int flags;
    __k3_u54 runtime, deadline, period;
    if (!k3_sf_decode(&attr->sched_flags, &flags))
        return false;
    if (flags & K3_SF_SUGOV)
        return true;
    if (!k3_dl_value(&attr->sched_runtime, &runtime) ||
        !k3_dl_value(&attr->sched_deadline, &deadline) ||
        !k3_dl_value(&attr->sched_period, &period))
        return false;
    /* Linux's unsigned int sysctls specify microseconds. Compare the
     * quotient and remainder so no conversion to ns can overflow. */
    if (!period.low && !period.high)
        period = deadline;
    if ((!runtime.high && runtime.low < 1024) ||
        runtime.high > deadline.high ||
        (runtime.high == deadline.high && runtime.low > deadline.low) ||
        deadline.high > period.high ||
        (deadline.high == period.high && deadline.low > period.low) ||
        attr->sched_period.octets[7] >= 128 ||
        attr->sched_deadline.octets[7] >= 128)
        return false;
    unsigned long rem = k3_u54_div_word(&period, 1000);
    if (period.high)
        return false;
    unsigned long us = period.low;
    return us >= min_us && (us < max_us || (us == max_us && !rem));
}
#endif
