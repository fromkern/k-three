/* SPDX-License-Identifier: GPL-2.0-only */
#include <net/ip.h>
#include <net/checksum.h>

static struct sk_buff packet;
static struct iphdr ip;
static struct net ns;
static struct ipstats_mib stats;
static struct inet_sock inet;

int k3_net_ipv4(void);
int k3_net_ipv4(void)
{
    unsigned char broadcast[20] = {0};
    char link[20];
    int low, high;
    __k3_u54 value;
    struct ipcm_cookie cookie;

    if (sizeof(struct inet_skb_parm) > sizeof(packet.cb)) return 1;
    packet.head = (unsigned char *)&ip;
    packet.network_header = 0;
    ip.version_ihl = k3_nibbles(4, 5);
    ip.saddr = k3_put_be32(0x7f000001);
    ip.daddr = k3_put_be32(0x7f000002);
    ip.tot_len = k3_put_be16(28);
    ip.ttl = k3_net_byte(64);
    ip.protocol = k3_net_byte(IPPROTO_ICMP);
    ip.frag_off = k3_put_be16(IP_DF);
    if (ip_hdrlen(&packet) != 20 || ip_is_fragment(&ip)) return 2;
    ip.check = ip_fast_csum(&ip, 5);
    if (ip_decrease_ttl(&ip) != 63 || k3_get_be16(ip_compute_csum(&ip, sizeof(ip))))
        return 3;
    ip.check = k3_put_be16(0xfeff);
    if (ip_decrease_ttl(&ip) != 62 || k3_get_be16(ip.check)) return 4;
    ip.check = k3_put_be16(0xffff);
    if (ip_decrease_ttl(&ip) != 61 || k3_get_be16(ip.check) != 256) return 5;
    ip.frag_off = k3_put_be16(IP_MF);
    if (!ip_is_fragment(&ip)) return 6;
    ip.frag_off = k3_put_be16(1);
    if (!ip_is_fragment(&ip)) return 7;
    ip.frag_off = k3_put_be16(0x8000);
    if (ip_is_fragment(&ip)) return 8;

    ip_eth_mc_map(k3_put_be32(0xeffe8123UL), link);
    if (link[0] != 1 || link[1] || link[2] != 94 || link[3] != 126 ||
        link[4] != 129 || link[5] != 35) return 9;
    broadcast[5] = 0xfa;
    ip_ib_mc_map(k3_put_be32(0xeffe8123UL), broadcast, link);
    if (link[5] != 26 || link[16] != 15 || link[17] != 254 ||
        link[18] != 129 || link[19] != 35) return 10;
    ns.ipv4.ip_local_ports.range = k3_port_range(32768, 60999);
    inet_get_local_port_range(&ns, &low, &high);
    if (low != 32768 || high != 60999) return 11;
    ns.ipv4.ip_local_ports.range = k3_port_range(0, 65535);
    inet_get_local_port_range(&ns, &low, &high);
    if (low || high != 65535) return 12;
    ipcm_init(&cookie);
    if (cookie.tos != -1) return 13;
    inet.inet_saddr = ip.saddr;
    inet.inet_rcv_saddr = ip.daddr;
    inet_reset_saddr(&inet.sk);
    if (k3_get_be32(inet.inet_saddr) || k3_get_be32(inet.inet_rcv_saddr)) return 14;

    ns.mib.ip_statistics = &stats;
    u64_stats_init(&stats.syncp);
    u64_stats_set(&stats.mibs[IPSTATS_MIB_INOCTETS], ((__k3_u54){ 7625597484986UL, 7 }));
    __IP_UPD_PO_STATS(&ns, IPSTATS_MIB_IN, 28);
    value = snmp_fold_field64(&stats, IPSTATS_MIB_INOCTETS, offsetof(struct ipstats_mib, syncp));
    if (value.low != 27 || value.high != 8) return 15;
    value = snmp_get_cpu_field64(&stats, 0, IPSTATS_MIB_INPKTS, offsetof(struct ipstats_mib, syncp));
    if (value.low != 1 || value.high) return 16;
    return 0;
}
