/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_UAPI_KNET_H
#define K3_UAPI_KNET_H

/* One complete IPv4 datagram per I/O. Only the packet uses wire octets,
 * each in its own native cell. Lengths and counters are ordinary T27 words. */
#define KNET_DEVICE "/dev/knet"
#define KNET_MTU 729
#define KNET_IP_LEN 20
#define KNET_ECHO_LEN 8
#define KNET_HEADERS (KNET_IP_LEN + KNET_ECHO_LEN)
#define KNET_LOCAL 2130706433L  /* 127.0.0.1 */
#define KNET_HOST 167772687L   /* 10.0.2.15/24 */
#define KNET_ROUTER 167772674L /* 10.0.2.2 */
#define KNET_ICMP 1
#define KNET_TCP 6
#define KNET_UDP 17
#define KNET_ECHO_REQUEST 8
#define KNET_ECHO_REPLY 0
#define KNET_STATS 0x4b41
#define KNET_FLOW 0x4b42

/* A successful active open changes this file description to a stream.
 * Address and port are native numbers, not packed sockaddr fields. */
#define KNET_CONNECT 0x4b43
struct knet_peer {
    long address;
    int port;
};

struct knet_flow {
    int id, port;
};

struct knet_stats {
    long tx_packets, rx_packets, echo_requests, echo_replies;
};

static inline int knet_get16(const int *p)
{
    return p[0] * 256 + p[1];
}

static inline void knet_put16(int *p, int value)
{
    p[0] = value / 256;
    p[1] = value % 256;
}

static inline long knet_address(const int *p)
{
    return knet_get16(p) * 65536L + knet_get16(p + 2);
}

static inline void knet_put_address(int *p, long address)
{
    knet_put16(p, address / 65536);
    knet_put16(p + 2, address % 65536);
}

/* Internet checksum. A trailing odd octet is the high half of a pair.
 * Even an entire maximum-length IPv4 packet sums inside a T27 word. */
static inline int knet_checksum(const int *p, int length)
{
    long sum = 0;
    while (length >= 2) {
        sum += knet_get16(p);
        p += 2;
        length -= 2;
    }
    if (length)
        sum += *p * 256;
    while (sum >= 65536)
        sum = sum / 65536 + sum % 65536;
    return 65535 - sum;
}

/* IPv4 pseudo-header and transport data, including the checksum on input. */
static inline int knet_transport_checksum(const int *ip, int length)
{
    long sum = 65535 - knet_checksum(ip + 12, 8) + ip[9] + length;
    sum += 65535 - knet_checksum(ip + KNET_IP_LEN, length);
    while (sum >= 65536)
        sum = sum / 65536 + sum % 65536;
    return 65535 - sum;
}

static inline int knet_udp_checksum(const int *ip, int length)
{
    return knet_transport_checksum(ip, length);
}

static inline void knet_ip_header(int *ip, int length, int id, long src, long dst, int protocol)
{
    ip[0] = 4 * 16 + 5;
    ip[1] = 0;
    knet_put16(ip + 2, length);
    knet_put16(ip + 4, id);
    knet_put16(ip + 6, 16384); /* Don't fragment. */
    ip[8] = 64;
    ip[9] = protocol;
    knet_put16(ip + 10, 0);
    knet_put_address(ip + 12, src);
    knet_put_address(ip + 16, dst);
    knet_put16(ip + 10, knet_checksum(ip, KNET_IP_LEN));
}

static inline void knet_ipv4_header(int *ip, int length, int id, long src, long dst)
{
    knet_ip_header(ip, length, id, src, dst, KNET_ICMP);
}
#endif
