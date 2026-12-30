/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NLA_H
#define K3_NLA_H

#include <linux/netlink.h>

/* Netlink policies compare fixed-width external integers. Keep the full
 * little-endian record for values outside a native word's range. */
static inline int k3_nla_compare(const unsigned char *a, const unsigned char *b,
                                 bool signed_field)
{
    if (signed_field && (a[7] >= 128) != (b[7] >= 128))
        return a[7] >= 128 ? -1 : 1;
    for (int i = 7; i >= 0; --i)
        if (a[i] != b[i])
            return a[i] < b[i] ? -1 : 1;
    return 0;
}

static inline u64 k3_nla_number(long n)
{
    u64 field;
    unsigned long magnitude = n < 0 ? -1 - n : n;

    for (int i = 0; i < 8; ++i) {
        unsigned int octet = magnitude % 256;

        field.octets[i] = n < 0 ? 255 - octet : octet;
        magnitude /= 256;
    }
    return field;
}

static inline s64 k3_nla_signed(long n)
{
    u64 field = k3_nla_number(n);
    s64 result;

    for (int i = 0; i < 8; ++i)
        result.octets[i] = field.octets[i];
    return result;
}

static inline s64 k3_nla_signed_limit(int width, bool upper)
{
    s64 field;

    for (int i = 0; i < 8; ++i) {
        if (i < width - 1)
            field.octets[i] = upper ? 255 : 0;
        else if (i == width - 1)
            field.octets[i] = upper ? 127 : 128;
        else
            field.octets[i] = upper ? 0 : 255;
    }
    return field;
}

static inline s64 k3_nla_sign_extend(const unsigned char *src, int width)
{
    s64 result;
    unsigned int fill = src[width - 1] >= 128 ? 255 : 0;

    for (int i = 0; i < 8; ++i)
        result.octets[i] = i < width ? src[i] : fill;
    return result;
}

/* The policy mask covers the low 32 wire bits. No upper bit may be set. */
static inline bool k3_nla_subset(unsigned long value, unsigned long mask)
{
    while (value) {
        if (value % 2 && !(mask % 2))
            return false;
        value /= 2;
        mask /= 2;
    }
    return true;
}

static inline bool k3_nla_mask_ok(u64 field, unsigned long mask)
{
    if (mask > 4294967295UL || !k3_nl_header_valid(&field, sizeof(field)))
        return false;
    for (int i = 4; i < 8; ++i)
        if (field.octets[i])
            return false;
    return k3_nla_subset(k3_nl_word(field.octets, 4), mask);
}

static inline bool k3_nla_bitfield_ok(const struct nla_bitfield32 *bf, unsigned long mask)
{
    unsigned long selector, value;

    if (!mask || mask > 4294967295UL || !k3_nl_header_valid(bf, sizeof(*bf)))
        return false;
    selector = k3_nl_word(bf->selector.octets, 4);
    value = k3_nl_word(bf->value.octets, 4);
    return k3_nla_subset(selector, mask) && k3_nla_subset(value, selector);
}
#endif
