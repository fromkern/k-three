/* SPDX-License-Identifier: GPL-2.0-only */
#include <net/udp.h>

static struct sk_buff skb;
static struct udp_hslot_main slots[8];
static struct udp_hslot four[8];
static struct udp_table table;

int k3_net_udp(void);
int k3_net_udp(void)
{
    u32 hash = k3_jhash_result(0xabcdef01UL);
    if (sizeof(struct udp_skb_cb) > SKB_GSO_CB_OFFSET ||
        SKB_GSO_CB_OFFSET + sizeof(struct skb_gso_cb) > sizeof(skb.cb)) return 1;
    UDP_SKB_CB(&skb)->cscov = 65535;
    if (gso_recursion_inc_test(&skb, 1) || !gso_recursion_inc_test(&skb, 1) ||
        UDP_SKB_CB(&skb)->cscov != 65535) return 2;
    if (k3_get_be16(k3_udp_port(hash, 32768, 60999)) != 40355 ||
        k3_get_be16(k3_udp_port(hash, 0, 65536)) != 17612) return 3;
    hash = k3_jhash_result(0xffff0000UL);
    if (k3_get_be16(k3_udp_port(hash, 32768, 60999)) != 60998 ||
        k3_get_be16(k3_udp_port(hash, 0, 65536)) != 65535) return 4;
    hash = k3_jhash_result(0);
    if (k3_get_be16(k3_udp_port(hash, 32768, 60999)) != 32768) return 5;
    table.hash2 = slots;
    table.hash4 = four;
    table.mask = 7;
    if (udp_hashslot2(&table, 0x1234567bUL) != &slots[3].hslot ||
        udp_hashslot4(&table, 0xfffffffeUL) != &four[6]) return 6;
    udp_hash4_inc(&slots[3].hslot);
    if (!udp_has_hash4(&slots[3].hslot)) return 7;
    udp_hash4_dec(&slots[3].hslot);
    if (udp_has_hash4(&slots[3].hslot)) return 8;
    return 0;
}
