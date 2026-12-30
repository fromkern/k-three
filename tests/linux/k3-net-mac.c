/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/hex.h>
#include <linux/if_ether.h>

int k3_net_mac(void);
int k3_net_mac(void)
{
    u8 addr[ETH_ALEN];
    unsigned char expected[] = { 0, 1, 16, 127, 171, 255 };
    char input[] = "00:01:10:7F:Ab:fF";
    int i;

    if (!mac_pton(input, addr))
        return 1;
    for (i = 0; i < ETH_ALEN; ++i)
        if (addr[i].octets[0] != expected[i])
            return 2;
    if (mac_pton("ff:ee:dd:cc:bb:a", addr) ||
        mac_pton("ff:ee:dd:cc:bb:fg", addr) ||
        mac_pton("aa-bb-cc-dd-ee-ff", addr) || mac_pton("", addr))
        return 3;
    input[16] = 256;
    if (mac_pton(input, addr))
        return 4;
    for (i = 0; i < ETH_ALEN; ++i)
        if (addr[i].octets[0] != expected[i])
            return 5;
    /* Linux accepts a MAC prefix in a longer option string. */
    if (!mac_pton("ff:cc:00:22:dd:ee,more", addr) ||
        addr[0].octets[0] != 255 || addr[5].octets[0] != 238)
        return 6;
    return 0;
}
