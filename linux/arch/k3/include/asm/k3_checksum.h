/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NET_CHECKSUM_H
#define K3_NET_CHECKSUM_H
#include <linux/types.h>
#include <uapi/asm/k3_net.h>

/* The checksum is an Internet wire field, not an arithmetic T27 mask.
 * Store both the 16-bit result and the opaque 32-bit partial in network
 * order. A native word can hold a pairwise sum including its carry. */
__wsum csum_partial(const void *buf, int len, __wsum seed);
__sum16 ip_compute_csum(const void *buf, int len);
__sum16 ip_fast_csum(const void *iph, unsigned int ihl);
__wsum csum_tcpudp_nofold(__be32 src, __be32 dst, unsigned int len,
                          unsigned int proto, __wsum seed);

static inline unsigned int csum_from32to16(unsigned long n)
{
    n = n % 65536UL + n / 65536UL;
    return n % 65536UL + n / 65536UL;
}

static inline __sum16 csum_fold(__wsum sum)
{
    return k3_put_be16(65535U - csum_from32to16(k3_get_be32(sum)));
}

static inline __wsum csum_unfold(__sum16 sum)
{
    return k3_put_be32(k3_get_be16(sum));
}

static inline __wsum csum_add(__wsum a, __wsum b)
{
    unsigned long n = k3_get_be32(a) + k3_get_be32(b);
    return k3_put_be32(n % 4294967296UL + n / 4294967296UL);
}

static inline __wsum k3_csum_complement(__wsum value)
{
    return k3_put_be32(4294967295UL - k3_get_be32(value));
}

static inline __sum16 k3_csum16_complement(__sum16 value)
{
    return k3_put_be16(65535U - k3_get_be16(value));
}

static inline __wsum csum_sub(__wsum a, __wsum b)
{
    return csum_add(a, k3_csum_complement(b));
}

static inline __sum16 csum16_add(__sum16 a, __be16 b)
{
    return k3_put_be16(csum_from32to16(k3_get_be16(a) + k3_get_be16(b)));
}

static inline __sum16 csum16_sub(__sum16 a, __be16 b)
{
    return csum16_add(a, k3_csum16_complement(b));
}

/* Odd fragment offsets exchange the high/low octet contributions. */
static inline __wsum csum_shift(__wsum sum, int offset)
{
    if (offset % 2) {
        unsigned long v = k3_get_be32(sum);
        return k3_put_be32(v / 256UL + (v % 256UL) * 16777216UL);
    }
    return sum;
}

static inline __sum16 csum_tcpudp_magic(__be32 src, __be32 dst, unsigned int len,
                                        unsigned int proto, __wsum seed)
{
    return csum_fold(csum_tcpudp_nofold(src, dst, len, proto, seed));
}

/* The packet starts at the first octet regardless of the parity of its
 * native cell address. Fold after each pair to bound even long streams. */
static inline unsigned int k3_do_csum(const unsigned char *data, int len)
{
    unsigned int sum = 0;
    while (len >= 2) {
        sum += k3_octet(data[0]) * 256U + k3_octet(data[1]);
        if (sum > 65535U)
            sum -= 65535U;
        data += 2;
        len -= 2;
    }
    if (len == 1)
        sum += k3_octet(data[0]) * 256U;
    return csum_from32to16(sum);
}

/* IPv6 pseudo-header fields are two 16-octet addresses, a big-endian
 * 32-bit length, three zero octets and one next-header octet. */
#define _HAVE_ARCH_IPV6_CSUM
struct in6_addr;
static inline __sum16 csum_ipv6_magic(const struct in6_addr *src, const struct in6_addr *dst,
                                      unsigned int len, unsigned int proto, __wsum seed)
{
    __wsum sum = csum_partial(src, 16, seed);
    sum = csum_partial(dst, 16, sum);
    sum = csum_add(sum, k3_put_be32(len));
    return csum_fold(csum_add(sum, k3_put_be32(k3_octet(proto))));
}

#define HAVE_ARCH_CSUM_ADD
#define HAVE_ARCH_CSUM_SHIFT
#endif
