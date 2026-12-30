/* SPDX-License-Identifier: GPL-2.0-only */
#include <net/netlink.h>
#include <asm/k3_nla.h>

int k3_net_nla(void);
int k3_net_nla(void)
{
    struct nla_bitfield32 flags;
    u64 max = k3_nla_number(-1);
    u64 half = { 0 };
    u64 small = k3_nla_number(0xffffffffL);
    s64 negative = k3_nla_signed(-1);
    s64 zero = k3_nla_signed(0);
    s64 min, upper, extended;
    unsigned char data[8] = { 0 };

    half.octets[7] = 128;
    if (k3_nla_compare(max.octets, half.octets, false) <= 0 ||
        k3_nla_compare(half.octets, small.octets, false) <= 0 ||
        k3_nla_compare(half.octets, small.octets, true) >= 0 ||
        k3_nla_compare(max.octets, negative.octets, true))
        return 1;
    for (int width = 1; width <= 8; width *= 2) {
        min = k3_nla_signed_limit(width, false);
        upper = k3_nla_signed_limit(width, true);
        if (k3_nla_compare(min.octets, negative.octets, true) >= 0 ||
            k3_nla_compare(negative.octets, zero.octets, true) >= 0 ||
            k3_nla_compare(upper.octets, zero.octets, true) <= 0)
            return 2;
        data[width - 1] = 128;
        extended = k3_nla_sign_extend(data, width);
        if (k3_nla_compare(extended.octets, min.octets, true))
            return 3;
        data[width - 1] = 0;
    }
    if (!k3_nla_mask_ok(small, 0xffffffffUL) ||
        k3_nla_mask_ok(small, 0x7fffffff) ||
        k3_nla_mask_ok(half, 0xffffffffUL))
        return 4;
    flags.selector = k3_nl_encode32(0x80000001UL);
    flags.value = k3_nl_encode32(0x80000000UL);
    if (!k3_nla_bitfield_ok(&flags, 0x80000001UL) ||
        k3_nla_bitfield_ok(&flags, 0x80000000UL))
        return 5;
    flags.value = k3_nl_encode32(2);
    if (k3_nla_bitfield_ok(&flags, 0xffffffffUL))
        return 6;
    flags.value.octets[0] = 256;
    if (k3_nla_bitfield_ok(&flags, 0xffffffffUL))
        return 7;
    flags.selector = k3_nl_encode32(0);
    flags.value = flags.selector;
    if (k3_nla_bitfield_ok(&flags, 0) || !k3_nla_bitfield_ok(&flags, 1))
        return 8;
    return 0;
}
