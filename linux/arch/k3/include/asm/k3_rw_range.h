/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_RW_RANGE_H
#define K3_RW_RANGE_H
#include <asm/k3_offsets.h>
#include <vdso/limits.h>
#include <linux/errno.h>

static inline int k3_rw_range(loff_t pos, size_t count, bool allow_unsigned)
{
    __k3_u54 mag;
    if (count > LONG_MAX)
        return -EINVAL;
    if (k3_s54_magnitude(&pos, &mag)) {
        if (!allow_unsigned)
            return -EINVAL;
        if (!mag.high && count >= mag.low)
            return -EOVERFLOW;
    } else if (!allow_unsigned) {
        loff_t increment = { count, 0 }, end;
        if (!k3_s54_combine(&pos, &increment, false, 0, &end))
            return -EINVAL;
    }
    return 0;
}
#endif
