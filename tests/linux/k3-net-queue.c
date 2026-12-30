/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/ethtool.h>
#include <linux/if_vlan.h>
#include <linux/tcp.h>
#include <net/sch_generic.h>

static struct sk_buff packet, copy;
static struct inet_connection_sock conn;
static struct net_device device;
static struct pcpu_lstats counts;
static struct request_sock request;

int k3_net_queue(void);
int k3_net_queue(void)
{
    struct psched_ratecfg rate = { 0 };
    struct tcphdr tcp = { 0 };
    __k3_u54 ns;
    u64 result;
    unsigned char expected[8] = { 188, 127, 7, 121, 239, 6, 0, 0 };
    unsigned int start;
    int i;

    if (sizeof(packet.vlan_all) != 4 ||
        offsetof(struct sk_buff, vlan_tci) != offsetof(struct sk_buff, vlan_proto) + 2)
        return 211;
    __vlan_hwaccel_put_tag(&packet, k3_put_be16(ETH_P_8021Q), 0xbabc);
    __vlan_hwaccel_copy_tag(&copy, &packet);
    __vlan_hwaccel_clear_tag(&packet);
    if (skb_vlan_tag_present(&packet) || !skb_vlan_tag_present(&copy) ||
        !eth_type_vlan(copy.vlan_proto) || skb_vlan_tag_get_id(&copy) != 0xabc ||
        !skb_vlan_tag_get_cfi(&copy) || skb_vlan_tag_get_prio(&copy) != 5)
        return 212;
    if (!vlan_hw_offload_capable(NETIF_F_HW_VLAN_CTAG_TX, copy.vlan_proto) ||
        vlan_hw_offload_capable(NETIF_F_HW_VLAN_STAG_TX, copy.vlan_proto))
        return 213;
    tcp.doff_flags[0].octets[0] = 0x5f;
    if (__tcp_hdrlen(&tcp) != 20)
        return 214;
    tcp.doff_flags[0].octets[0] = 0xf0;
    if (__tcp_hdrlen(&tcp) != 60)
        return 215;
    conn.icsk_ack.pingpong = 254;
    inet_csk_inc_pingpong_cnt((struct sock *)&conn);
    inet_csk_inc_pingpong_cnt((struct sock *)&conn);
    if (conn.icsk_ack.pingpong != 255)
        return 216;
    conn.icsk_rto = 5;
    conn.icsk_backoff = 4;
    if (inet_csk_rto_backoff(&conn, 100) != 80 || inet_csk_rto_backoff(&conn, 79) != 79)
        return 217;
    request.rsk_rcv_wnd.octets[2] = 1;
    if (tcp_synack_window(&request) != 65535)
        return 218;
    rate.linklayer = TC_LINKLAYER_ATM;
    rate.mult = 8;
    rate.shift = 2;
    ns = psched_l2t_ns(&rate, 49);
    if (ns.high || ns.low != 212)
        return 219;
    ns = k3_psched_scale(4294967295UL, 4294967295UL, 32);
    if (ns.high || ns.low != 4294967294UL)
        return 220;
    device.lstats = &counts;
    u64_stats_init(&counts.syncp);
    u64_stats_set(&counts.bytes, ((__k3_u54){ 7625597484986UL, 0 }));
    dev_lstats_add(&device, 2);
    do {
        start = u64_stats_fetch_begin(&counts.syncp);
        ns = u64_stats_read(&counts.bytes);
    } while (u64_stats_fetch_retry(&counts.syncp, start));
    if (ns.low != 1 || ns.high != 1 || counts.packets.v.low != 1)
        return 221;
    result = k3_net_count_export(ns);
    for (i = 0; i < 8; i++)
        if (result.octets[i] != expected[i])
            return 222;
    return 0;
}
