/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NET_STATS_H
#define K3_NET_STATS_H

#include <linux/types.h>
#include <asm/k3_div54.h>

/* Device counters wrap at the full native 54-trit width. */
static inline void k3_net_count_add(__k3_u54 *counter, __k3_u54 value)
{
    unsigned long old = counter->low;

    counter->low += value.low;
    counter->high += value.high + (counter->low < old);
}

/* The external rtnetlink counter carries the low 64 binary digits. */
static inline u64 k3_net_count_export(__k3_u54 total)
{
    u64 record;
    int i;

    for (i = 0; i < 8; i++)
        record.octets[i] = k3_u54_div_word(&total, 256);
    return record;
}
#endif
