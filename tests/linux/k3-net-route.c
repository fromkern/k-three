/* SPDX-License-Identifier: GPL-2.0-only */
#include <net/route.h>

static struct inetpeer_addr left, right;
static struct rtable route;
static struct flowi4 flow;
static struct inet_sock inet;

int k3_net_route(void);
int k3_net_route(void)
{
    __be32 dst = k3_put_be32(0x7f000001UL);
    u32 mark;

    inetpeer_set_addr_v4(&left, dst);
    inetpeer_set_addr_v4(&right, dst);
    if (inetpeer_addr_cmp(&left, &right)) return 1;
    right.a4.vif = 65536;
    if (inetpeer_addr_cmp(&left, &right) >= 0 || inetpeer_addr_cmp(&right, &left) <= 0)
        return 2;
    right.a4.vif = 0;
    right.a4.addr = k3_put_be32(0x7f000002UL);
    if (inetpeer_addr_cmp(&left, &right) >= 0) return 3;
    right.family = AF_INET6;
    if (inetpeer_addr_cmp(&left, &right) >= 0) return 4;
    left.family = AF_INET6;
    right.a6 = left.a6;
    right.a6.s6_addr[15] = k3_net_byte(255);
    if (inetpeer_addr_cmp(&left, &right) >= 0) return 5;
    if (TABLE_LOCAL_INDEX == TABLE_MAIN_INDEX ||
        TABLE_LOCAL_INDEX >= FIB_TABLE_HASHSZ || TABLE_MAIN_INDEX >= FIB_TABLE_HASHSZ)
        return 6;
    route.rt_gw4 = k3_put_be32(0xc0000201UL);
    if (!rt_is_output_route(&route) || k3_get_be32(rt_nexthop(&route, dst)) != 0x7f000001UL)
        return 7;
    route.rt_is_input = 1;
    route.rt_gw_family = AF_INET;
    if (!rt_is_input_route(&route) || k3_get_be32(rt_nexthop(&route, dst)) != 0xc0000201UL)
        return 8;
    route.rt_pmtu = 2147483647UL;
    route.rt_mtu_locked = true;
    if (route.rt_pmtu != 2147483647UL) return 9;
    inet.tos = k3_net_byte(255);
    flow.flowi4_dscp = ip_sock_rt_tos(&inet.sk);
    if (flow.flowi4_dscp.octets[0] != 252 || !fib_dscp_masked_match(k3_net_byte(28), &flow) ||
        fib_dscp_masked_match(k3_net_byte(252), &flow)) return 10;
    inet.sk.sk_mark = 0xfedcba98UL;
    mark = k3_ip_route_mark(&inet.sk);
    if (k3_b2_load((const u8 *)&mark) != 0xfedcba98UL) return 11;
    mark = k3_ip_route_mark(NULL);
    if (k3_b2_load((const u8 *)&mark)) return 12;
    return 0;
}
