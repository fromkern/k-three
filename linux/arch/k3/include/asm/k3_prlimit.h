/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_PRLIMIT_H
#define K3_PRLIMIT_H
#include <linux/resource.h>
#include <linux/sysinfo.h>
#include <vdso/limits.h>
#include <asm/k3_wire.h>
#include <asm/k3_math54.h>
#include <asm/k3_page_units.h>

static inline _Bool k3_rlimit_decode(const __u64 *wire, unsigned long *out)
{
    unsigned long low, high;
    if (!k3_wire_get(wire->octets, 8, 0, 32, &low) ||
        !k3_wire_get(wire->octets, 8, 32, 32, &high))
        return 0;
    *out = high > (RLIM_INFINITY - low) / 4294967296UL ?
           RLIM_INFINITY : high * 4294967296UL + low;
    return 1;
}

static inline void k3_rlimit_encode(unsigned long value, __u64 *out)
{
    __u64 wire = { 0 };
    unsigned long lo = value % 4294967296UL;
    unsigned long hi = value / 4294967296UL;
    if (value == RLIM_INFINITY)
        hi = lo = 4294967295UL;
    if (!k3_wire_put(wire.octets, 8, 0, 32, lo) ||
        !k3_wire_put(wire.octets, 8, 32, 32, hi))
        __builtin_trap();
    *out = wire;
}

static inline struct __kernel_old_timeval k3_usage_time(__k3_u54 ns)
{
    unsigned long usec = k3_u54_div_word(&ns, 1000000000UL) / 1000UL;
    return (struct __kernel_old_timeval){ (long)ns.low, (long)usec };
}

/* The Linux memory totals may still be in pages. Scale every field only
 * if total RAM plus swap fits in one natural word after conversion. */
static inline void k3_sysinfo_scale(struct sysinfo *info)
{
    unsigned long unit = info->mem_unit;
    if (!unit || info->totalram > ULONG_MAX / unit ||
        info->totalswap > ULONG_MAX / unit - info->totalram)
        return;
    info->mem_unit = 1;
    info->totalram *= unit;
    info->freeram *= unit;
    info->sharedram *= unit;
    info->bufferram *= unit;
    info->totalswap *= unit;
    info->freeswap *= unit;
    info->totalhigh *= unit;
    info->freehigh *= unit;
}
#endif
