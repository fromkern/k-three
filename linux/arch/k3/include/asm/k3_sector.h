/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_SECTOR_H
#define K3_SECTOR_H
#include <asm/k3_math54.h>

/* Linux addresses block devices in 512-octet units. Carry counts as
 * native natural T54 values and reject fractional sector conversions. */
static inline unsigned long k3_sectors_per_block(unsigned long size)
{
    if (!size || size % SECTOR_SIZE)
        __builtin_trap();
    return size / SECTOR_SIZE;
}

static inline __k3_u54 k3_scale_sectors(__k3_u54 count, unsigned long scale)
{
    __k3_u54 factor = { scale, 0 };
    __k3_u54 one = { 1, 0 };
    __k3_u54 result;
    if (!k3_u54_muldiv(&count, &factor, &one, &result))
        __builtin_trap();
    return result;
}
#endif
