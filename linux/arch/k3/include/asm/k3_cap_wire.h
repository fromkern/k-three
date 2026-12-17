/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_CAP_WIRE_H
#define K3_CAP_WIRE_H
#include <linux/capability.h>
#include <asm/k3_wire.h>

/* capget and capset interleave the effective, permitted and inheritable
 * fields. Only the UAPI boundary uses paired four-octet records. */
static inline void k3_cap_export(const kernel_cap_t *set, u32 *low, u32 *high)
{
    u32 pair[2];
    bitmap_to_arr32(pair, set->words, K3_CAP_COUNT);
    *low = pair[0];
    *high = pair[1];
}

static inline bool k3_cap_import(kernel_cap_t *set, const u32 *low, const u32 *high)
{
    u32 pair[2];
    pair[0] = *low;
    pair[1] = *high;
    /* The bitmap primitive traps on malformed internal records. Reject
     * untrusted non-octets before calling it, including unused tail cells. */
    for (int i = 0; i < 4; ++i)
        if (pair[0].octets[i] > 255 || pair[1].octets[i] > 255)
            return false;
    bitmap_from_arr32(set->words, pair, K3_CAP_COUNT);
    return true;
}
#endif
