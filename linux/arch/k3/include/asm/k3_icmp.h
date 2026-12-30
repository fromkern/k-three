/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_ICMP_H
#define K3_ICMP_H

#include <linux/icmp.h>
#include <linux/jiffies.h>

/* The caller caps elapsed ticks at HZ. Split before multiplying so a
 * nonnegative sysctl rate up to INT_MAX fits in a single T27 cell. */
static inline int k3_icmp_refill(int rate, unsigned long ticks)
{
    return (rate / HZ) * ticks + (rate % HZ) * ticks / HZ;
}

/* Consume can leave negative credit. Only saturate the upper bound. */
static inline int k3_icmp_credit(int old, int incr, int burst)
{
    return old >= burst - incr ? burst : old + incr;
}

/* Linux exposes icmp_ratemask as a signed numeric sysctl. Negative masks
 * select the complement of -1 - mask, including the common -1 for all. */
static inline bool k3_icmp_mask_allow(int mask, int type, int code)
{
    unsigned int selector = 1;
    int value = mask < 0 ? -1 - mask : mask;

    if (type < 0 || type > NR_ICMP_TYPES)
        return true;
    if (type == ICMP_DEST_UNREACH && code == ICMP_FRAG_NEEDED)
        return true;
    for (int i = 0; i < type; i++)
        selector *= 2;
    return value / selector % 2 == (mask < 0);
}
#endif
