/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/types.h>
#include <linux/netdev_features.h>
#include <net/flow_dissector.h>
#include <net/dst_ops.h>
#include <net/netmem.h>

int k3_net_metadata(void);
int k3_net_metadata(void)
{
    netdev_features_t all = k3_net_range(0, NETDEV_FEATURE_COUNT);
    netdev_features_t gso = NETIF_F_GSO_MASK;
    netdev_features_t base = netdev_base_features(all);
    netdev_features_t empty = { 0 };
    netdev_features_t required = netdev_base_features(empty);
    struct flow_dissector fd = { 0 };
    struct flow_dissector_key_vlan vlan;
    struct flow_dissector_key_mpls mpls = { 0 };
    unsigned long start = (unsigned long)&fd;
    unsigned long step = sizeof(struct page);
    int index, count = NETDEV_FEATURE_COUNT;

    for_each_netdev_feature(all, index) {
        count--;
        if (index != count) return 21;
    }
    if (count || find_next_netdev_feature(empty, NETDEV_FEATURE_COUNT) != -1) return 22;
    if (k3_net_intersects(base, NETIF_F_ONE_FOR_ALL) ||
        !k3_net_intersects(base, NETIF_F_HW_HSR_DUP) ||
        !k3_net_intersects(required, NETIF_F_FSO) ||
        !k3_net_intersects(required, NETIF_F_NOCACHE_COPY)) return 23;
    for (index = 0; index < NETDEV_FEATURE_COUNT; index++) {
        netdev_features_t bit = __NETIF_F_BIT(index);
        if (find_next_netdev_feature(bit, index) != -1 ||
            find_next_netdev_feature(bit, index + 1) != index) return 24;
        if (k3_net_intersects(bit, gso) !=
            (index >= NETIF_F_GSO_SHIFT && index <= NETIF_F_GSO_LAST)) return 25;
    }
    for (index = FLOW_DISSECTOR_KEY_MAX - 1; index >= 0; index--) {
        if (dissector_uses_key(&fd, index)) return 26;
        k3_dissector_set_key(&fd, index);
        if (!dissector_uses_key(&fd, index)) return 27;
    }
    if (dissector_uses_key(&fd, FLOW_DISSECTOR_KEY_MAX)) return 28;
    k3_dissector_set_vlan(&vlan, 0xbabc);
    if (k3_get_be16(vlan.vlan_tci) != 0xaabc) return 29;
    dissector_set_mpls_lse(&mpls, FLOW_DIS_MPLS_MAX - 1);
    if (mpls.used_lses != 729) return 30;

    /* Neither an arbitrary pointer digit nor the signed address boundary
     * identifies the owner of a descriptor. */
    if (k3_netmem_is_iov(0, start, 3) ||
        k3_netmem_is_iov(start, start, 3) ||
        k3_netmem_is_iov(start + step * 2, start, 3) ||
        !k3_netmem_is_iov(start - 1, start, 3) ||
        !k3_netmem_is_iov(start + 1, start, 3) ||
        !k3_netmem_is_iov(start + step * 3, start, 3)) return 31;
    for (index = 0; index < 3; index++) {
        unsigned long addr = 7625597484986UL - index;
        netmem_ref mem = net_iov_to_netmem((struct net_iov *)addr);
        if ((unsigned long)__netmem_clear_lsb(mem) != addr ||
            (unsigned long)__netmem_to_page(page_to_netmem((struct page *)addr)) != addr)
            return 32;
    }
    return 0;
}
