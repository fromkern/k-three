/* SPDX-License-Identifier: GPL-2.0-only */
#include <net/ip.h>
#include <net/xfrm.h>
#include <net/addrconf.h>
#include <net/dst_metadata.h>
#include <linux/pim.h>

static struct xfrm_state state;
static struct flowi flow;
static struct in6_addr ip6, group;
static IP_TUNNEL_DECLARE_FLAGS(tunnel_flags);

int k3_net_selectors(void);
int k3_net_selectors(void)
{
    __be32 addr = k3_put_be32(0x7f000001);
    __be32 peer = k3_put_be32(0x7f000003);
    __be64 id = key32_to_tunnel_id(addr);
    union flowi_uli ports;
    unsigned char mac[] = { 0, 1, 2, 3, 4, 5 };
    u8 eui[8];
    struct pimhdr pim;
    u32 mark;
    if (!addr4_match(addr, peer, 30) || addr4_match(addr, peer, 31) ||
        !addr4_match(addr, peer, 0) || addr4_match(addr, addr, 33)) return 1;
    flow.flowi_proto = k3_net_byte(IPPROTO_ICMP);
    ports.icmpt.type = k3_net_byte(8);
    ports.icmpt.code = k3_net_byte(1);
    if (k3_get_be16(xfrm_flowi_sport(&flow, &ports)) != 8 ||
        k3_get_be16(xfrm_flowi_dport(&flow, &ports)) != 1) return 2;
    flow.flowi_proto = k3_net_byte(IPPROTO_GRE);
    ports.gre_key = k3_put_be32(0xf0341234);
    if (k3_get_be16(xfrm_flowi_sport(&flow, &ports)) != 0xf034 ||
        k3_get_be16(xfrm_flowi_dport(&flow, &ports)) != 0x1234) return 3;
    state.props.smark.m = k3_put_be32(0x555500ff);
    state.props.smark.v = k3_put_be32(0x0f0f12ab);
    mark = xfrm_smark_get(k3_put_be32(0xaaaacdef), &state);
    if (k3_get_be32(mark) != 0xafafcdab) return 4;
    if (id.octets[0] || id.octets[4] != 127 || id.octets[7] != 1 ||
        k3_get_be32(tunnel_id_to_key32(id)) != 0x7f000001) return 5;
    ip_tunnel_flags_from_be16(tunnel_flags, k3_put_be16(0x9132));
    if (!test_bit(IP_TUNNEL_VTI_BIT, tunnel_flags) ||
        k3_get_be16(ip_tunnel_flags_to_be16(tunnel_flags)) != 0x9132) return 6;
    ip_tunnel_flags_from_be16(tunnel_flags, k3_put_be16(0x8031));
    if (test_bit(IP_TUNNEL_VTI_BIT, tunnel_flags) ||
        k3_get_be16(ip_tunnel_flags_to_be16(tunnel_flags)) != 0x8031) return 7;
    pim.type = k3_net_byte(0x2f);
    if (pim_hdr_version(&pim) != 2 || pim_hdr_type(&pim) != 15 ||
        !pim_ipv4_all_pim_routers(k3_put_be32(0xe000000d))) return 8;
    addrconf_addr_eui48(eui, mac);
    if (eui[0].octets[0] != 2 || eui[3].octets[0] != 255 ||
        eui[4].octets[0] != 254 || eui[7].octets[0] != 5) return 9;
    ip6.s6_addr32[3] = k3_put_be32(0x12345678);
    addrconf_addr_solict_mult(&ip6, &group);
    if (!ipv6_addr_is_solict_mult(&group) ||
        k3_get_be32(group.s6_addr32[3]) != 0xff345678 ||
        ipv6_addr_is_ll_all_nodes(&group)) return 10;
    return 0;
}
