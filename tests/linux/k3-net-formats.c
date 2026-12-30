/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/ethtool.h>
#include <linux/netfilter.h>
#include <linux/unaligned.h>
#include <linux/virtio_features.h>

static unsigned char buffer[10];
static struct ethtool_cmd cmd;
static union nf_inet_addr addr, bits;
static u64 flags[2], mask[2], stats[3];

int k3_net_formats(void);
int k3_net_formats(void)
{
    u32 speed = { { 0x78, 0x56, 0x34, 0x12 } };
    u64 mac = { { 1, 2, 3, 4, 5, 6, 7, 8 } };
    unsigned char *octets = (unsigned char *)&addr;
    unsigned char *select = (unsigned char *)&bits;
    u64 result;
    unsigned int i;

    ethtool_cmd_speed_set(&cmd, speed);
    if (cmd.speed.octets[0] != 120 || cmd.speed_hi.octets[1] != 18)
        return 251;
    speed = ethtool_cmd_speed(&cmd);
    if (!ethtool_validate_speed(speed) || speed.octets[2] != 52 ||
        ethtool_rxfh_indir_default(13, 5) != 3 ||
        ethtool_mm_frag_size_add_to_min(3) != 252)
        return 252;
    speed.octets[3] = 128;
    if (ethtool_validate_speed(speed))
        return 253;
    ethtool_stats_init(stats, 2);
    for (i = 0; i < 8; i++)
        if (stats[0].octets[i] != 255 || stats[1].octets[i] != 255 || stats[2].octets[i])
            return 254;
    put_unaligned_be48(mac, buffer + 1);
    result = get_unaligned_be48(buffer + 1);
    if (buffer[0] || buffer[1] != 6 || buffer[6] != 1 || buffer[7] ||
        result.octets[5] != 6 || result.octets[6] || result.octets[7])
        return 255;
    put_unaligned_le64(mac, buffer + 1);
    result = get_unaligned_be64(buffer + 1);
    for (i = 0; i < 8; i++)
        if (result.octets[i] != 8 - i)
            return 256;
    put_unaligned_le24(speed, buffer + 1);
    speed = get_unaligned_le24(buffer + 1);
    if (speed.octets[3] || speed.octets[2] != 52 || buffer[4] != 4)
        return 257;
    flags[1].octets[7] = 255;
    mask[1].octets[7] = 83;
    virtio_features_andnot(flags, flags, mask);
    if (flags[1].octets[7] != 172 || virtio_features_equal(flags, mask) ||
        VIRTIO_U64(127) != 1 || k3_virtio_weight(127) != 128)
        return 258;
    octets[15] = 0xa5;
    select[15] = 0x3c;
    nf_inet_addr_mask(&addr, &addr, &bits);
    if (octets[15] != 0x24 || nf_inet_addr_cmp(&addr, &bits) ||
        NF_DROP_GETERR(NF_DROP_ERR(-22)) != -22 || NF_QUEUE_NR(257) != 16842755)
        return 259;
    return 0;
}
