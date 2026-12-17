/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_ASYNC_H
#define K3_ASYNC_H
#include <asm/k3_scale.h>
#include <asm/k3_math54.h>

/* The caller serializes both allocation paths with async_lock. */
static inline __k3_u54 k3_async_take(__k3_u54 *next)
{
    __k3_u54 cookie = *next;
    if (!++next->low)
        next->high++;
    return cookie;
}

static inline _Bool k3_async_reached(__k3_u54 first, __k3_u54 target)
{
    return first.high > target.high ||
           (first.high == target.high && first.low >= target.low);
}

static inline char *k3_async_decimal(char *buf, __k3_u54 value)
{
    buf[k3_num_to_str54(buf, 26, &value, 0)] = 0;
    return buf;
}
#endif
