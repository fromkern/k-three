/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef KNET_TCP_H
#define KNET_TCP_H
#include "knet_eth.h"

struct knet_stream;
int knet_tcp_connect(struct knet_stream **out, struct knet_stats *stats,
                     const struct knet_peer *peer);
int knet_tcp_write(struct knet_stream *s, const char __user *p, size_t n);
int knet_tcp_read(struct knet_stream *s, char __user *p, size_t n);
void knet_tcp_close(struct knet_stream *s);
#endif
