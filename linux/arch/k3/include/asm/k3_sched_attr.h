/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_SCHED_ATTR_H
#define K3_SCHED_ATTR_H
#include <asm/k3_dl_params.h>

/* A native cell can hold values outside the octet range. Validate
 * every supplied field before kernel helpers consume the record. */
static inline bool k3_attr_valid(const struct sched_attr *attr)
{
    const unsigned char *cells = (const unsigned char *)attr;
    for (int i = 0; i < sizeof(*attr); i++)
        if (cells[i] > 255)
            return false;
    return true;
}

static inline unsigned long k3_attr_word(const unsigned char *cells)
{
    unsigned long raw;
    if (!k3_wire_get(cells, 4, 0, 32, &raw))
        __builtin_trap();
    return raw;
}

static inline long k3_attr_signed(const unsigned char *cells)
{
    long n = k3_attr_word(cells);
    return n >= 2147483648L ? n - 4294967296L : n;
}

static inline void k3_put_attr_word(unsigned char *cells, long n)
{
    if (n < -2147483648L || n > 4294967295L ||
        !k3_wire_put(cells, 4, 0, 32, n < 0 ? 4294967296L + n : n))
        __builtin_trap();
}

static inline bool k3_slice_changed(const struct sched_attr *attr, __k3_u54 slice)
{
    __k3_u54 runtime;
    if (!k3_dl_value(&attr->sched_runtime, &runtime))
        __builtin_trap();
    return runtime.low != slice.low || runtime.high != slice.high;
}
#endif
