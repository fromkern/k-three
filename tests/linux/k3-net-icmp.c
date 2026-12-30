/* SPDX-License-Identifier: GPL-2.0-only */
#include <net/ip.h>
#include <asm/k3_icmp.h>

int k3_net_icmp(void);
int k3_net_icmp(void)
{
    for (int type = 0; type <= NR_ICMP_TYPES; type++) {
        bool limited = type == ICMP_DEST_UNREACH || type == ICMP_SOURCE_QUENCH ||
                       type == ICMP_TIME_EXCEEDED || type == ICMP_PARAMETERPROB;

        if (k3_icmp_mask_allow(0x1818, type, 0) == limited)
            return 1;
        if (k3_icmp_mask_allow(-1, type, 0) || !k3_icmp_mask_allow(0, type, 0))
            return 2;
    }
    if (!k3_icmp_mask_allow(-1, ICMP_DEST_UNREACH, ICMP_FRAG_NEEDED) ||
        !k3_icmp_mask_allow(-1, ICMP_EXT_ECHO, 0) ||
        !k3_icmp_mask_allow(-257, ICMP_ECHO, 0) ||
        k3_icmp_mask_allow(256, ICMP_ECHO, 0))
        return 3;
    if (k3_icmp_refill(INT_MAX, HZ) != INT_MAX ||
        k3_icmp_refill(INT_MAX, 1) != INT_MAX / HZ ||
        k3_icmp_refill(HZ + 1, HZ - 1) != HZ - 1 ||
        k3_icmp_refill(1, HZ - 1) != 0)
        return 4;
    if (k3_icmp_credit(INT_MAX - 1, INT_MAX, INT_MAX) != INT_MAX ||
        k3_icmp_credit(-2, 1, 10) != -1 ||
        k3_icmp_credit(-2, 12, 10) != 10 ||
        k3_icmp_credit(8, 1, 5) != 5)
        return 5;
    return 0;
}
