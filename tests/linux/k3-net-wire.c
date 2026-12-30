/* SPDX-License-Identifier: GPL-2.0-only */
/* Packet layout and checksum tests. No socket or packet transmission here. */
#include <linux/types.h>
#include <linux/in.h>
#include <linux/ip.h>
#include <linux/icmp.h>
#include <uapi/linux/ipv6.h>
#include <uapi/linux/icmpv6.h>
#include <uapi/linux/tcp.h>
#include <uapi/linux/igmp.h>
#include <uapi/linux/if_pppox.h>
#include <linux/sockptr.h>
#include <net/flow.h>
#include <net/checksum.h>

_Static_assert(sizeof(struct iphdr) == 20, "IPv4");
_Static_assert(sizeof(struct icmphdr) == 8, "ICMP");
_Static_assert(sizeof(struct icmp_ext_hdr) == 4, "ICMP extension");
_Static_assert(sizeof(struct tcphdr) == 20, "TCP");
_Static_assert(sizeof(struct ipv6hdr) == 40, "IPv6");
_Static_assert(sizeof(struct icmp6hdr) == 8, "ICMPv6");
_Static_assert(sizeof(struct igmpv3_query) == 12, "IGMPv3");
_Static_assert(sizeof(struct pppoe_hdr) == 6, "PPPoE");

struct cache_probe {
    __cacheline_group_begin_aligned(rx);
    unsigned long packets;
    __cacheline_group_end_aligned(rx);
};
_Static_assert(sizeof(struct cache_probe) == 1, "cacheline markers");

struct echo_frame {
    struct iphdr ip;
    struct icmphdr icmp;
    unsigned char data[5];
};
struct echo_frame frame;
static struct sk_buff outgoing;
struct tcphdr segment;

int k3_net_wire(void);
int k3_net_wire(void)
{
    struct iphdr *ip = &frame.ip;
    struct icmphdr *icmp = &frame.icmp;
    const unsigned char *wire = (const unsigned char *)icmp;
    __wsum zero = k3_put_be32(0);
    __wsum body;
    __sum16 check;
    int split;

    sockptr_t native = KERNEL_SOCKPTR(ip);
    sockptr_t user = USER_SOCKPTR(ip);
    struct flowi4 flow;

    CACHELINE_ASSERT_GROUP_MEMBER(struct cache_probe, rx, packets);
    CACHELINE_ASSERT_GROUP_SIZE(struct cache_probe, rx, 1);
    if (!sockptr_is_kernel(native) || sockptr_is_kernel(user) ||
        native.kernel != ip || user.user != ip) return 8;
    /* Start with an empty linear skb, leaving room for both headers. */
    outgoing.head = (unsigned char *)&frame;
    outgoing.data = outgoing.head;
    outgoing.end = outgoing.head + sizeof(frame);
    skb_reset_tail_pointer(&outgoing);
    skb_reserve(&outgoing, sizeof(frame));
    if (__skb_push(&outgoing, sizeof(frame.data)) != frame.data) return 12;
    __skb_push(&outgoing, sizeof(*icmp));
    skb_reset_transport_header(&outgoing);
    __skb_push(&outgoing, sizeof(*ip));
    skb_reset_network_header(&outgoing);
    if (ip_hdr(&outgoing) != ip || icmp_hdr(&outgoing) != icmp ||
        skb_headroom(&outgoing) || skb_tailroom(&outgoing)) return 13;
    ip->version_ihl = k3_nibbles(4, 5);
    iph_set_totlen(ip, outgoing.len);
    if (skb_ip_totlen(&outgoing) != sizeof(frame) || ip_transport_len(&outgoing) != 13)
        return 14;
    ip->id = k3_put_be16(0x4567);
    ip->frag_off = k3_put_be16(0x4000);
    ip->ttl = k3_net_byte(64);
    ip->protocol = k3_net_byte(IPPROTO_ICMP);
    ip->saddr = k3_put_be32(INADDR_LOOPBACK);
    ip->daddr = k3_put_be32(0x7f000002);
    if (k3_high_nibble(ip->version_ihl) != 4 ||
        !ipv4_is_loopback(ip->daddr) || ipv4_is_loopback(k3_put_be32(0x80000000)) ||
        !ipv4_is_multicast(k3_put_be32(0xefffffff)) || ipv4_is_multicast(ip->saddr) ||
        !ipv4_is_lbcast(k3_put_be32(0xffffffff))) return 1;
    flowi4_init_output(&flow, LOOPBACK_IFINDEX, zero, k3_net_byte(255),
                       k3_net_byte(0), ip->protocol, k3_net_byte(0),
                       ip->daddr, ip->saddr, k3_put_be16(0), k3_put_be16(0),
                       GLOBAL_ROOT_UID);
    if (flow.flowi4_dscp.octets[0] != 252 || flow.flowi4_iif != LOOPBACK_IFINDEX ||
        k3_get_be32(flow.daddr) != 0x7f000002 || k3_get_be32(flow.flowi4_secid) ||
        k3_get_be32(flow.flowi4_multipath_hash)) return 9;
    ip->check = ip_fast_csum(ip, k3_low_nibble(ip->version_ihl));
    if (k3_get_be16(ip_compute_csum(ip, sizeof(*ip)))) return 2;

    icmp->type = k3_net_byte(ICMP_ECHO);
    icmp->un.echo.id = k3_put_be16(0xabcd);
    icmp->un.echo.sequence = k3_put_be16(0x102);
    frame.data[0] = 255;
    frame.data[1] = 128;
    frame.data[2] = 1;
    frame.data[3] = 0;
    frame.data[4] = 27;
    body = csum_partial(frame.data, sizeof(frame.data), zero);
    icmp->checksum = csum_fold(csum_partial(icmp, sizeof(*icmp), body));
    for (split = 0; split <= 13; split++) {
        __wsum first = csum_partial(wire, split, zero);
        __wsum last = csum_partial(wire + split, 13 - split, zero);
        if (k3_get_be16(csum_fold(csum_block_add(first, last, split)))) return 3;
    }
    if (k3_get_be32(csum_add(k3_put_be32(0xffffffff), k3_put_be32(1))) != 1) return 4;
    check = k3_put_be16(0xdd2f);
    csum_replace2(&check, k3_put_be16(0x5555), k3_put_be16(0x3285));
    if (k3_get_be16(check) != 0) return 5;
    check = ip->check;
    csum_replace4(&check, ip->daddr, ip->saddr);
    ip->daddr = ip->saddr;
    if (k3_get_be16(ip_compute_csum(ip, sizeof(*ip))) == 0) return 6;
    ip->check = check;
    if (k3_get_be16(ip_compute_csum(ip, sizeof(*ip)))) return 10;
    ip->daddr = k3_put_be32(0x7f000002);
    csum_replace4(&check, ip->saddr, ip->daddr);
    ip->check = check;
    if (k3_get_be16(ip_compute_csum(ip, sizeof(*ip)))) return 7;

    segment.source = k3_put_be16(12345);
    segment.dest = k3_put_be16(443);
    segment.doff_flags[0] = k3_nibbles(5, 0);
    segment.doff_flags[1] = k3_net_byte(2);
    segment.window = k3_put_be16(65535);
    segment.check = csum_tcpudp_magic(ip->saddr, ip->daddr, sizeof(segment),
                                      IPPROTO_TCP, csum_partial(&segment, sizeof(segment), zero));
    frame.data[1] = 256;
    if (k3_get_be32(k3_csum_user_data(frame.data, sizeof(frame.data)))) return 11;
    frame.data[1] = 128;
    {
        skb_dstref_t saved = { 7625597484986UL, true };
        skb_dstref_t moved;

        skb_dstref_restore(&outgoing, saved);
        moved = skb_dstref_steal(&outgoing);
        if (outgoing._skb_refdst || outgoing._skb_dst_noref ||
            moved.address != saved.address || !moved.noref) return 15;
        saved.address--;
        saved.noref = false;
        skb_dstref_restore(&outgoing, saved);
        moved = skb_dstref_steal(&outgoing);
        if (moved.address != saved.address || moved.noref) return 16;
    }
    return 0;
}
