/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/compat.h>

int k3_net_compat(void);
int k3_net_compat(void)
{
    s32 negative = k3_compat_time32(-1);
    s32 wrapped = k3_compat_time32(-4294967295L);
    s32 upper = k3_compat_time32(2147483648L);
    int i;

    for (i = 0; i < 4; i++)
        if (negative.octets[i] != 255 || wrapped.octets[i] != (i == 0) ||
            upper.octets[i] != (i == 3 ? 128 : 0))
            return 201;
    if (compat_ptr(ptr_to_compat((void *)4294967295UL)) != (void *)4294967295UL ||
        compat_ptr(ptr_to_compat(NULL)))
        return 202;
    return 0;
}
