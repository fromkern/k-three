/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef KNET_ETH_H
#define KNET_ETH_H
#include <uapi/asm/k3_knet.h>

/* Replaces a valid outgoing IPv4 packet with the matched response. */
int knet_eth_exchange(int *ip, int length, struct knet_stats *stats);
#endif
