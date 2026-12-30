/* SPDX-License-Identifier: GPL-2.0-only */
#include <net/arp.h>
#include <net/ndisc.h>

static struct {
    struct nd_opt_hdr hdr;
    unsigned char data[22];
} option;

int k3_net_discovery(void);
int k3_net_discovery(void)
{
    u32 key[4], rnd[4], hash;
    const struct net_device *dev = (const struct net_device *)7625597484986UL;

    key[0] = k3_jhash_result(0x87654321UL);
    key[1] = k3_jhash_result(0xffffffffUL);
    key[2] = k3_jhash_result(0x80008000UL);
    key[3] = k3_jhash_result(0xfedcba98UL);
    rnd[0] = k3_jhash_result(0xffff0001UL);
    rnd[1] = k3_jhash_result(0xaaaa5555UL);
    rnd[2] = k3_jhash_result(0xbaddecafUL);
    rnd[3] = k3_jhash_result(0x7ffeffffUL);
    hash = arp_hashfn(key, dev, rnd);
    if (k3_b2_load((const u8 *)&hash) != 0xc3ee3a74UL) return 1;
    hash = ndisc_hashfn(key, dev, rnd);
    if (k3_b2_load((const u8 *)&hash) != 0xd626aa87UL) return 2;
    /* Equal low halves, distinct high trits. No device is dereferenced. */
    hash = arp_hashfn(key, (const struct net_device *)1UL, rnd);
    if (k3_b2_load((const u8 *)&hash) != 0x44454320UL) return 3;
    hash = arp_hashfn(key, (const struct net_device *)4294967297UL, rnd);
    if (k3_b2_load((const u8 *)&hash) != 0x44444321UL) return 4;
    if (sizeof(option.hdr) != 2 || __ndisc_opt_addr_space(6, 0) != 8 ||
        __ndisc_opt_addr_space(7, 0) != 16 || __ndisc_opt_addr_space(20, 2) != 24)
        return 5;
    option.hdr.nd_opt_len = k3_net_byte(1);
    if (__ndisc_opt_addr_data(&option.hdr, 6, 0) != (u8 *)option.data ||
        __ndisc_opt_addr_data(&option.hdr, 7, 0)) return 6;
    option.hdr.nd_opt_len = k3_net_byte(3);
    if (__ndisc_opt_addr_data(&option.hdr, 20, 2) != (u8 *)(option.data + 2))
        return 7;
    return 0;
}
