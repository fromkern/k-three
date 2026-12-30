/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/etherdevice.h>
#include <uapi/linux/ethtool.h>

static struct netdev_hw_addr hw;
static unsigned char base[6] = { 0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc };
static unsigned char minimum[6] = { 0x0e, 0xbc, 0x99, 0xf4, 0xda, 0xdf };
static unsigned char group[6] = { 1, 0, 0x5e, 127, 0x90, 0x12 };
static unsigned char reserved[6] = { 1, 0x80, 0xc2, 0, 0, 15 };
static unsigned char header[ETH_HLEN], other[ETH_HLEN];

int k3_net_ether(void);
int k3_net_ether(void)
{
    unsigned char *a = hw.addr;
    u64 cookie = { { 0x34, 0x56, 0x78, 0x90, 0xfe, 1, 2, 3 } };
    u64 ring = ethtool_get_flow_spec_ring(cookie);
    u64 vf = ethtool_get_flow_spec_ring_vf(cookie);
    u64 encoded;
    u32 crc;
    int i;

    for (i = 0; i < 8; i++)
        if (ring.octets[i] != (i < 4 ? cookie.octets[i] : 0) ||
            vf.octets[i] != (i == 0 ? 254 : 0))
            return 181;
    if (!is_zero_ether_addr(a) || is_valid_ether_addr(a))
        return 182;
    eth_addr_dec(a);
    if (!is_broadcast_ether_addr(a) || !is_multicast_ether_addr_64bits(a))
        return 183;
    eth_addr_inc(a);
    if (!is_zero_ether_addr(a))
        return 184;
    ether_addr_copy(a, base);
    if (!is_valid_ether_addr(a) || !is_local_ether_addr(a))
        return 185;
    encoded = ether_addr_to_u64(a);
    if (encoded.octets[0] != 0xbc || encoded.octets[5] != 0x12 ||
        encoded.octets[6] || encoded.octets[7])
        return 186;
    eth_addr_add(a, -3812798742493L);
    if (!ether_addr_equal_64bits(a, minimum))
        return 187;
    eth_addr_add(a, 3812798742493L);
    if (!ether_addr_equal_64bits(a, base))
        return 188;
    u64_to_ether_addr(encoded, a);
    crc = eth_hw_addr_crc(&hw);
    /* bitrev32(~crc32(12:34:56:78:9a:bc)), independently computed. */
    if (k3_b2_load((const u8 *)&crc) != 0xd4e8fe95UL)
        return 189;
    if (!ether_addr_is_ipv4_mcast(group) || !is_link_local_ether_addr(reserved))
        return 190;
    group[3]++;
    reserved[5]++;
    if (ether_addr_is_ipv4_mcast(group) || is_link_local_ether_addr(reserved))
        return 191;
    if (!eth_proto_is_802_3(k3_put_be16(1536)) ||
        eth_proto_is_802_3(k3_put_be16(1535)) || compare_ether_header(header, other))
        return 192;
    for (i = 0; i < ETH_HLEN; i++) {
        other[i] = 255;
        if (!compare_ether_header(header, other))
            return 193;
        other[i] = 0;
    }
    return 0;
}
