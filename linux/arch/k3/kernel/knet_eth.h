/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef KNET_ETH_H
#define KNET_ETH_H
#include <uapi/asm/k3_knet.h>

/* Ethernet II payload limit. The raw ICMP/UDP API remains one T27 page. */
#define KNET_ETH_MTU 1500

/* Replaces a valid outgoing IPv4 packet with the matched response. */
int knet_eth_exchange(int *ip, int length, struct knet_stats *stats);

/* A stream owns the polled interface between reserve and release. */
struct knet_link {
    int mac[6];
    long remote;
    struct knet_stats *stats;
};
int knet_link_reserve(struct knet_link *link);
void knet_link_release(struct knet_link *link);
int knet_link_write(struct knet_link *link, const int *ip, int n);
int knet_link_read(struct knet_link *link, int *ip, int start, int timeout);
int knet_clock(void);
#endif
