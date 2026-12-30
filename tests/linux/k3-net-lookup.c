/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/inetdevice.h>
#include <linux/jhash.h>

static struct in_ifaddr local;
static unsigned long raw[3] = { 0, 7625597484986UL, 3812798742494UL };

static unsigned long result(u32 word)
{
    return k3_b2_load((const u8 *)&word);
}

int k3_net_lookup(void);
int k3_net_lookup(void)
{
    /* Reference vectors from Linux 6.18.67 jhash2 and jhash. The raw key
     * contains six low-to-high octets for each full-width native cell. */
    u32 words[5];
    u32 seed = k3_jhash_result(0xf1234567UL);
    words[0] = k3_put_be32(0x7f000001UL);
    words[1] = k3_put_be32(0x7f000002UL);
    words[2] = k3_jhash_result(0xabcdef01UL);
    words[3] = k3_jhash_result(0xffffffffUL);
    words[4] = k3_jhash_result(0x10002UL);
    if (result(jhash2(words, 0, seed)) != 3486581846UL) return 81;
    if (result(jhash_1word(words[0], seed)) != 1338627394UL) return 82;
    if (result(jhash_2words(words[0], words[1], seed)) != 584425742UL) return 83;
    if (result(jhash_3words(words[0], words[1], words[2], seed)) != 3276057159UL)
        return 84;
    if (result(jhash2(words, 4, seed)) != 1956616918UL ||
        result(jhash2(words, 5, seed)) != 2195148084UL) return 85;
    if (result(jhash(raw, 3, seed)) != 738463300UL) return 86;
    return 0;
}

int k3_net_mask(void);
int k3_net_mask(void)
{
    int prefix;
    unsigned long span = 4294967296UL;
    local.ifa_address = k3_put_be32(0);
    for (prefix = 0; prefix <= 32; prefix++) {
        __be32 mask = inet_make_mask(prefix);
        local.ifa_mask = mask;
        if (inet_mask_len(mask) != prefix ||
            k3_get_be32(mask) != 4294967296UL - span ||
            bad_mask(mask, mask)) return 87;
        if (!inet_ifa_match(k3_put_be32(span - 1), &local)) return 88;
        if (prefix && inet_ifa_match(k3_put_be32(span), &local)) return 89;
        if (span > 1 && !bad_mask(mask, k3_put_be32(1))) return 90;
        span /= 2;
    }
    local.ifa_mask = k3_put_be32(0xff00ffffUL);
    local.ifa_address = k3_put_be32(0x7f000001UL);
    if (!bad_mask(local.ifa_mask, k3_put_be32(0)) ||
        !inet_ifa_match(k3_put_be32(0x7f050001UL), &local) ||
        inet_ifa_match(k3_put_be32(0x7f050002UL), &local)) return 91;
    return 0;
}
