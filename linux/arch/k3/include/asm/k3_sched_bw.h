/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_SCHED_BW_H
#define K3_SCHED_BW_H
#include <asm/k3_math54.h>

/* Fixed-point bandwidth and CPU capacity use powers of three. Cancel
 * the common scale before division to avoid truncating a wide product. */
_Static_assert(BW_UNIT == 3486784401UL && SCHED_CAPACITY_SCALE == 59049UL,
               "T27 scheduler fixed-point scales");
static inline __k3_u54 k3_dl_scaled(__k3_u54 bw)
{
    k3_u54_div_word(&bw, BW_UNIT / SCHED_CAPACITY_SCALE);
    return bw;
}

static inline bool k3_dl_capacity_fits(__k3_u54 density, unsigned long capacity)
{
    __k3_u54 scaled = k3_dl_scaled(density);
    return !scaled.high && scaled.low <= capacity;
}

static inline unsigned long k3_dl_capacity(__k3_u54 running)
{
    __k3_u54 scaled = k3_dl_scaled(running);
    if (scaled.high)
        __builtin_trap();
    return scaled.low;
}
#endif
