/* SPDX-License-Identifier: GPL-2.0-only */
#include <net/ipv6.h>

static struct in6_addr addr, other, mask;
static struct ipv6hdr hdr;
static u32 words[4];

int k3_net_address(void);
int k3_net_address(void)
{
    if (sizeof(hdr) != 40 || sizeof(addr) != 16 ||
        sizeof(struct inet6_skb_parm) > sizeof(((struct sk_buff *)0)->cb))
        return 1;
    if (!ipv6_addr_any(&addr) || ipv6_addr_loopback(&addr)) return 2;
    addr.s6_addr[15] = k3_net_byte(1);
    if (!ipv6_addr_loopback(&addr) || ipv6_addr_any(&addr) ||
        ipv6_addr_diff(&addr, &other) != 127) return 3;
    ipv6_addr_set_v4mapped(k3_put_be32(0x7f000001), &addr);
    if (!ipv6_addr_v4mapped_loopback(&addr) || ipv6_addr_loopback(&addr) ||
        k3_get_be32(addr.s6_addr32[2]) != 65535) return 4;
    addr.s6_addr[12] = k3_net_byte(128);
    if (!ipv6_addr_v4mapped(&addr) || ipv6_addr_v4mapped_loopback(&addr)) return 5;
    addr.s6_addr32[0] = k3_put_be32(0x2001001f);
    if (!ipv6_addr_orchid(&addr) || ipv6_addr_v4mapped(&addr)) return 6;
    addr.s6_addr32[0] = k3_put_be32(0xff320001);
    if (!ipv6_addr_is_multicast(&addr) || IPV6_ADDR_MC_SCOPE(&addr) != 2 ||
        !IPV6_ADDR_MC_FLAG_PREFIX(&addr) || !IPV6_ADDR_MC_FLAG_TRANSIENT(&addr) ||
        IPV6_ADDR_MC_FLAG_RENDEZVOUS(&addr)) return 7;
    ipv6_addr_be32_to_cpu(words, addr.s6_addr32);
    if (words[0].octets[0] != 1 || words[0].octets[3] != 255) return 8;
    ipv6_addr_cpu_to_be32(other.s6_addr32, words);
    if (!ipv6_addr_equal(&addr, &other) || ipv6_addr_diff(&addr, &other) != 128 ||
        !ipv6_prefix_equal(&addr, &other, 128)) return 9;
    other.s6_addr[8] = k3_net_byte(15);
    if (ipv6_addr_diff(&addr, &other) != 68 || !ipv6_prefix_equal(&addr, &other, 68) ||
        ipv6_prefix_equal(&addr, &other, 69)) return 10;
    mask.s6_addr[8] = k3_net_byte(240);
    if (ipv6_masked_addr_cmp(&addr, &mask, &other)) return 11;
    mask.s6_addr[8] = k3_net_byte(129);
    if (!ipv6_masked_addr_cmp(&addr, &mask, &other)) return 12;
    addr.s6_addr[8] = k3_net_byte(185);
    ipv6_addr_prefix(&mask, &addr, 67);
    if (mask.s6_addr[8].octets[0] != 160 || mask.s6_addr[15].octets[0] ||
        !ipv6_prefix_equal(&addr, &mask, 67)) return 13;
    ipv6_addr_prefix_copy(&other, &addr, 67);
    if (other.s6_addr[8].octets[0] != 175 || other.s6_addr[15].octets[0] != 1)
        return 14;
    ipv6_addr_prefix(&mask, &addr, 0);
    if (!ipv6_addr_any(&mask) || !ipv6_prefix_equal(&addr, &mask, 0)) return 15;
    ipv6_addr_prefix_copy(&mask, &addr, 128);
    if (!ipv6_addr_equal(&addr, &mask)) return 16;
    ip6_flow_hdr(&hdr, 0xab, k3_put_be32(0xcdef0));
    if (k3_get_be32(*(const __be32 *)&hdr) != 0x6abcdef0 ||
        k3_get_be32(ip6_flowlabel(&hdr)) != 0xcdef0 ||
        k3_get_be32(ip6_flowinfo(&hdr)) != 0xabcdef0 ||
        ip6_tclass(ip6_flowinfo(&hdr)).octets[0] != 0xab ||
        k3_get_be32(ip6_make_flowinfo(0xab, ip6_flowlabel(&hdr))) != 0xabcdef0)
        return 17;
    ipv6_set_payload_len(&hdr, 65535);
    if (k3_get_be16(hdr.payload_len) != 65535) return 18;
    ipv6_set_payload_len(&hdr, 65536);
    if (k3_get_be16(hdr.payload_len)) return 19;
    if (k3_get_be32(ip6_make_flowinfo(0x33, k3_put_be32(0x05512345))) != 0x07712345)
        return 20;
    if (ipv6_addr_cmp(&addr, &other) <= 0 || ipv6_addr_cmp(&other, &addr) >= 0)
        return 21;
    return 0;
}
