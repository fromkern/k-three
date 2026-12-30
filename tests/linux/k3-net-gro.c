/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/etherdevice.h>
#include <net/ip.h>
#include <net/gro.h>

static struct sk_buff packet;
static struct iphdr ip, first;
static struct ipv6hdr ip6, other6;
static unsigned char address[ETH_ALEN] = { 2, 0, 0, 0, 0, 255 };

int k3_net_gro(void);
int k3_net_gro(void)
{
    struct napi_gro_cb *cb = NAPI_GRO_CB(&packet);
    unsigned char *src = (unsigned char *)&ip6.saddr;
    unsigned char *dst = (unsigned char *)&ip6.daddr;

    if (!is_valid_ether_addr(address))
        return 1;
    address[5] = 256;
    if (is_valid_ether_addr(address))
        return 2;
    cb->count = 1;
    first.id = k3_put_be16(65535);
    ip.id = k3_put_be16(0);
    if (inet_gro_flush(&ip, &first, &packet, false) || cb->ip_fixedid)
        return 3;
    ip.id = first.id;
    if (inet_gro_flush(&ip, &first, &packet, true) || cb->ip_fixedid != (1 << 1))
        return 4;
    cb->count = 2;
    if (!inet_gro_flush(&ip, &first, &packet, false) ||
        inet_gro_flush(&ip, &first, &packet, true))
        return 5;
    ip.id = k3_put_be16(1);
    if (inet_gro_flush(&ip, &first, &packet, false) ||
        !inet_gro_flush(&ip, &first, &packet, true))
        return 6;
    ip.frag_off = k3_put_be16(IP_DF);
    if (!inet_gro_flush(&ip, &first, &packet, false))
        return 7;
    ip.frag_off = k3_put_be16(0);
    ip.ttl = k3_net_byte(63);
    if (!inet_gro_flush(&ip, &first, &packet, false))
        return 8;
    ip.ttl = first.ttl;
    ip.tos = k3_net_byte(1);
    if (!inet_gro_flush(&ip, &first, &packet, false))
        return 9;
    ip6.version_priority = other6.version_priority = k3_net_byte(0x60);
    ip6.flow_lbl[0] = k3_net_byte(15);
    if (ipv6_gro_flush(&ip6, &other6))
        return 10;
    ip6.flow_lbl[0] = k3_net_byte(16);
    if (!ipv6_gro_flush(&ip6, &other6))
        return 11;
    /* IPv6 pseudo-header for 2001:db8::1 to 2001:db8::2, 65537 octets, UDP. */
    src[0] = dst[0] = 32;
    src[1] = dst[1] = 1;
    src[2] = dst[2] = 13;
    src[3] = dst[3] = 184;
    src[15] = 1;
    dst[15] = 2;
    if (k3_get_be16(csum_ipv6_magic(&ip6.saddr, &ip6.daddr, 65537,
                                    IPPROTO_UDP, k3_put_be32(0))) != 0xa477)
        return 12;
    return 0;
}
