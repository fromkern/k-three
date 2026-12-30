/* SPDX-License-Identifier: GPL-2.0-only WITH Linux-syscall-note */
#ifndef K3_NET_OCTETS_H
#define K3_NET_OCTETS_H

#include <asm/types.h>

/* Network order applies to the packet only. One wire octet occupies a
 * native cell. No conversion may silently discard a non-octet trit. */
static inline unsigned int k3_octet(unsigned int n)
{
    if (n > 255)
        __builtin_trap();
    return n;
}

static inline unsigned int k3_get_be16(__u16 field)
{
    return k3_octet(field.octets[0]) * 256U + k3_octet(field.octets[1]);
}

static inline unsigned long k3_get_be32(__u32 field)
{
    unsigned long value = 0;
    int i;

    for (i = 0; i < 4; i++)
        value = value * 256UL + k3_octet(field.octets[i]);
    return value;
}

static inline __u16 k3_put_be16(unsigned long n)
{
    __u16 field;
    field.octets[0] = k3_octet(n / 256);
    field.octets[1] = n % 256;
    return field;
}

static inline __u32 k3_put_be32(unsigned long n)
{
    __u32 field;
    int i;

    if (n > 4294967295UL)
        __builtin_trap();
    for (i = 3; i >= 0; i--) {
        field.octets[i] = n % 256;
        n /= 256;
    }
    return field;
}

static inline __u8 k3_net_byte(unsigned int n)
{
    __u8 field;
    field.octets[0] = k3_octet(n);
    return field;
}

static inline unsigned int k3_high_nibble(__u8 field)
{
    return k3_octet(field.octets[0]) / 16;
}

static inline unsigned int k3_low_nibble(__u8 field)
{
    return k3_octet(field.octets[0]) % 16;
}

static inline __u8 k3_nibbles(unsigned int high, unsigned int low)
{
    if (high > 15 || low > 15)
        __builtin_trap();
    return k3_net_byte(high * 16 + low);
}
#endif
