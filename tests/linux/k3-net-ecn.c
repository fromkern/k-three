/* SPDX-License-Identifier: GPL-2.0-only */
#include <net/ip.h>
#include <net/inet_ecn.h>
#include <net/ip6_fib.h>

static struct iphdr ip;
static struct ipv6hdr ip6;
static struct sk_buff skb;
static struct fib6_info route;

int k3_net_ecn(void);
int k3_net_ecn(void)
{
    unsigned int inner, outer;
    bool ce;
    int rc;
    __be32 flow = k3_put_be32(0x6e2abcde);

    ip.version_ihl = k3_net_byte(0x45);
    ip.tos = k3_net_byte(0xaa);
    ip.check = ip_fast_csum(&ip, 5);
    if (!IP_ECN_set_ect1(&ip) || ip.tos.octets[0] != 0xa9 ||
        k3_get_be16(ip_fast_csum(&ip, 5))) return 1;
    if (!IP_ECN_set_ce(&ip) || !IP_ECN_set_ce(&ip) || ip.tos.octets[0] != 0xab ||
        k3_get_be16(ip_fast_csum(&ip, 5))) return 2;
    ipv4_copy_dscp(0x53, &ip);
    if (ip.tos.octets[0] != 0x53 || k3_get_be16(ip_fast_csum(&ip, 5))) return 3;
    IP_ECN_clear(&ip);
    if (ip.tos.octets[0] != 0x50 || IP_ECN_set_ce(&ip)) return 4;
    for (inner = 0; inner < 4; inner++)
        for (outer = 0; outer < 4; outer++) {
            __u8 a = k3_net_byte(0x7c + outer);
            __u8 b = k3_net_byte(0x80 + inner);
            __u8 enc = INET_ECN_encapsulate(a, b);
            if (enc.octets[0] != 0x7c + (inner == 3 ? 2 : inner)) return 5;
            ce = false;
            rc = __INET_ECN_decapsulate(a, b, &ce);
            if (rc != (!inner && outer ? (outer == 3 ? 2 : 1) : 0) ||
                ce != (inner && outer == 3)) return 6;
        }
    *(__be32 *)&ip6 = flow;
    skb.ip_summed = CHECKSUM_COMPLETE;
    skb.csum = flow;
    if (!IP6_ECN_set_ect1(&skb, &ip6) ||
        k3_get_be32(*(__be32 *)&ip6) != 0x6e1abcde ||
        k3_get_be32(skb.csum) != 0x6e1abcde) return 7;
    if (!IP6_ECN_set_ce(&skb, &ip6) || k3_get_be32(skb.csum) != 0x6e3abcde)
        return 8;
    IP6_ECN_flow_init(flow);
    if (k3_get_be32(flow) != 0x6e0abcde) return 9;
    route.fib6_flags.octets[2] = 0xbf;
    fib6_set_expires(&route, 123);
    if (route.expires != 123 || !k3_fib6_expires(&route) ||
        route.fib6_flags.octets[2] != 255) return 10;
    fib6_clean_expires(&route);
    if (route.expires || k3_fib6_expires(&route) ||
        route.fib6_flags.octets[2] != 0xbf) return 11;
    return 0;
}
