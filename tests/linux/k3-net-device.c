/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/netdevice.h>
#include <linux/net.h>
#include <net/scm.h>
#include <net/busy_poll_time.h>
#include <linux/dynamic_queue_limits.h>

/* Drive the actual upstream enqueue path across the last tick. */
volatile unsigned long jiffies;
static struct dql queue;

static struct net_device device;
static struct sk_buff owner, clone;
static struct skb_shared_info shared;

int k3_net_device(void);
int k3_net_device(void)
{
    int index = 0;
    netdev_features_t hw = NETIF_F_HW_CSUM;
    netdev_features_t ip = NETIF_F_IP_CSUM;
    netdev_features_t common = netdev_intersect_features(hw, ip);

    if (!can_checksum_protocol(common, k3_put_be16(ETH_P_IP)) ||
        can_checksum_protocol(common, k3_put_be16(ETH_P_IPV6)) ||
        !can_checksum_protocol(hw, k3_put_be16(ETH_P_IPV6)) ||
        can_checksum_protocol(hw, k3_put_be16(ETH_P_FCOE))) return 41;
    if (!net_gso_ok(NETIF_F_GSO_SOFTWARE, SKB_GSO_TCPV4 | SKB_GSO_TCP_FIXEDID) ||
        net_gso_ok(NETIF_F_TSO, SKB_GSO_TCPV4 | SKB_GSO_TCP_FIXEDID_INNER) ||
        !net_gso_ok(NETIF_F_GSO_FRAGLIST, SKB_GSO_FRAGLIST)) return 42;
    device.hard_header_len = 14;
    device.needed_headroom = 2;
    if (HH_DATA_ALIGN(14) != 16 || HH_DATA_OFF(14) != 2 ||
        HH_DATA_OFF(16) || LL_RESERVED_SPACE(&device) != 32 ||
        LL_RESERVED_SPACE_EXTRA(&device, 16) != 48) return 43;
    device.num_tc = 3;
    if (netdev_set_prio_tc_map(&device, 19, 2) ||
        netdev_get_prio_tc_map(&device, 3) != 2 ||
        netdev_set_prio_tc_map(&device, 19, 3) != -EINVAL) return 44;
    prefetch((void *)(index++));
    prefetchw((void *)(index++));
    if (index != 2) return 45;

    owner.end = (unsigned char *)&shared;
    clone.end = owner.end;
    __skb_header_release(&owner);
    owner.cloned = true;
    clone.cloned = true;
    atomic_inc(&shared.dataref);
    if (!skb_cloned(&owner) || skb_header_cloned(&clone)) return 46;
    atomic_inc(&shared.dataref);
    if (!skb_header_cloned(&clone)) return 47;
    if (skb_data_unref(&clone, &shared) || skb_header_cloned(&clone)) return 48;
    if (skb_data_unref(&owner, &shared) || skb_cloned(&clone)) return 49;
    if (!skb_data_unref(&clone, &shared)) return 50;
    jiffies = ULONG_MAX;
    dql_queue_stall(&queue);
    if (queue.history_head != ULONG_MAX / 27 ||
        queue.history[DQL_HIST_LEN - 1] != (1UL << 26)) return 51;
    queue.history[0] = 3;
    jiffies = 0;
    dql_queue_stall(&queue);
    if (queue.history_head || queue.history[0] != 1 ||
        queue.history[DQL_HIST_LEN - 1] != (1UL << 26)) return 52;
    jiffies = 26;
    dql_queue_stall(&queue);
    dql_queue_stall(&queue);
    if (queue.history[0] != 1 + (1UL << 26)) return 53;
    jiffies = 27 * DQL_HIST_LEN + 1;
    dql_queue_stall(&queue);
    if (queue.history[0] != 3 || queue.history[DQL_HIST_LEN - 1]) return 54;
    /* Use both limbs. (3^27 * 1024) ns wraps to zero poll ticks. */
    if (k3_busy_poll_ticks((__k3_u54){ 1023, 0 }) ||
        k3_busy_poll_ticks((__k3_u54){ 1024, 0 }) != 1 ||
        k3_busy_poll_ticks((__k3_u54){ 0, 1 }) != 7446872543UL ||
        k3_busy_poll_ticks((__k3_u54){ ULONG_MAX, 1023 }) != ULONG_MAX ||
        k3_busy_poll_ticks((__k3_u54){ 0, 1024 })) return 55;
    return 0;
}
