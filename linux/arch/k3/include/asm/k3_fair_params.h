/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_FAIR_PARAMS_H
#define K3_FAIR_PARAMS_H
#include <asm/k3_wire.h>
#include <uapi/linux/sched/types.h>
#include <linux/sched/prio.h>
#include <vdso/time64.h>

/* Decode only the SCHED_NORMAL/BATCH fields. A nonzero high half is
 * already above the upper slice bound. Never truncate it to one cell. */
static inline bool k3_fair_params(const struct sched_attr *attr,
                                 int *nice_value, __k3_u54 *slice)
{
    unsigned long n, low, high;
    if (!k3_wire_get(attr->sched_nice.octets, 4, 0, 32, &n) ||
        !k3_wire_get(attr->sched_runtime.octets, 8, 0, 32, &low) ||
        !k3_wire_get(attr->sched_runtime.octets, 8, 32, 32, &high))
        return false;
    long value = n >= 2147483648UL ? (long)n - 4294967296L : (long)n;
    if (value < MIN_NICE || value > MAX_NICE)
        return false;
    if (high || low > NSEC_PER_MSEC * 100)
        low = NSEC_PER_MSEC * 100;
    else if (low && low < NSEC_PER_MSEC / 10)
        low = NSEC_PER_MSEC / 10;
    *nice_value = value;
    *slice = (__k3_u54){low, 0};
    return true;
}
#endif
