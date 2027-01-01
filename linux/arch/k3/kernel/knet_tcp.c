// SPDX-License-Identifier: EUPL-1.2
/* Active TCP for the synchronous K3NIC endpoint. One in-flight transmit
 * segment, cumulative ACKs and a two-segment receive window. */
#include <linux/errno.h>
#include <linux/slab.h>
#include <linux/random.h>
#include <linux/uaccess.h>
#include "knet_tcp.h"

#define TX_MSS 536
#define RX_MSS (KNET_ETH_MTU - 40)
#define WINDOW (2 * RX_MSS)
#define FIN 1
#define SYN 2
#define RST 4
#define PSH 8
#define ACK 16
#define URG 32
#define SEQ_SPACE 4294967296L

struct knet_stream {
    struct knet_link link;
    int local_port, remote_port, ip_id;
    int mss, window, established, eof, error;
    long una, next, rcv;
    int buffered;
    int data[WINDOW];
    int in[KNET_ETH_MTU], out[40 + TX_MSS];
};

/* Sequence numbers are native T27 values. Wrap only the protocol field. */
static long advance(long seq, int count)
{
    return (seq + count) % SEQ_SPACE;
}

static long distance(long seq, long base)
{
    long d = seq - base;
    if (d >= SEQ_SPACE / 2)
        d -= SEQ_SPACE;
    if (d < -SEQ_SPACE / 2)
        d += SEQ_SPACE;
    return d;
}

static int flag(int flags, int selector)
{
    return flags / selector % 2;
}

static int knet_tcp_emit(struct knet_stream *s, int flags, long seq, int size)
{
    int *tcp = s->out + KNET_IP_LEN;
    int h = flags == SYN ? 24 : 20;
    int n = KNET_IP_LEN + h + size;
    s->ip_id = (s->ip_id + 1) % 65536;
    knet_ip_header(s->out, n, s->ip_id, KNET_HOST, s->link.remote, KNET_TCP);
    knet_put16(tcp, s->local_port);
    knet_put16(tcp + 2, s->remote_port);
    knet_put_address(tcp + 4, seq);
    knet_put_address(tcp + 8, s->rcv);
    tcp[12] = h / 4 * 16;
    tcp[13] = flags;
    knet_put16(tcp + 14, WINDOW - s->buffered);
    knet_put16(tcp + 16, 0);
    knet_put16(tcp + 18, 0);
    if (flags == SYN) {
        tcp[20] = 2;
        tcp[21] = 4;
        knet_put16(tcp + 22, RX_MSS);
    }
    knet_put16(tcp + 16, knet_transport_checksum(s->out, h + size));
    return knet_link_write(&s->link, s->out, n);
}

static int tcp_acknowledge(struct knet_stream *s)
{
    return knet_tcp_emit(s, ACK, s->next, 0);
}

static int tcp_options(struct knet_stream *s, const int *tcp, int end)
{
    int pos = 20;
    while (pos < end) {
        int kind = tcp[pos], len;
        if (!kind)
            break;
        if (kind == 1) {
            pos++;
            continue;
        }
        if (pos + 1 >= end)
            return -EBADMSG;
        len = tcp[pos + 1];
        if (len < 2 || pos + len > end)
            return -EBADMSG;
        if (kind == 2) {
            int offered;
            if (len != 4)
                return -EBADMSG;
            offered = knet_get16(tcp + pos + 2);
            if (!offered)
                return -EBADMSG;
            if (offered < s->mss)
                s->mss = offered;
        }
        pos += len;
    }
    return 0;
}

/* Drop gaps and re-ACK the next expected sequence. Skip a retransmitted
 * prefix, never delivering duplicate bytes or advancing over a gap. */
static int knet_tcp_input(struct knet_stream *s, int n)
{
    const int *tcp = s->in + KNET_IP_LEN;
    int h = tcp[12] / 16 * 4, flags = tcp[13], i;
    int size = n - KNET_IP_LEN - h;
    long seq, ack, delta;
    if (knet_get16(tcp) != s->remote_port || knet_get16(tcp + 2) != s->local_port)
        return 0;
    seq = knet_address(tcp + 4);
    ack = knet_address(tcp + 8);
    if (!s->established) {
        if (!flag(flags, ACK) || ack != s->next)
            return 0;
        if (flag(flags, RST))
            return -ECONNREFUSED;
        if (!flag(flags, SYN) || flag(flags, FIN) || tcp_options(s, tcp, h))
            return 0;
        s->established = 1;
        seq = advance(seq, 1);
        s->rcv = seq;
    } else {
        if (flag(flags, RST))
            return seq == s->rcv ? -ECONNRESET : 0;
        if (flag(flags, SYN) || !flag(flags, ACK) || distance(seq, s->rcv) > 0 ||
            distance(ack, s->next) > 0)
            return tcp_acknowledge(s);
        if (distance(seq, s->rcv) + size + flag(flags, FIN) < 0)
            return tcp_acknowledge(s);
    }
    if (flag(flags, URG))
        return -EOPNOTSUPP;
    if (distance(ack, s->una) >= 0 && seq == s->rcv) {
        s->una = ack;
        s->window = knet_get16(tcp + 14);
    }
    if (!size && !flag(flags, SYN) && !flag(flags, FIN))
        return 0;
    if (s->eof)
        return tcp_acknowledge(s);
    delta = distance(s->rcv, seq);
    for (i = delta; i < size && s->buffered < WINDOW; i++) {
        s->data[s->buffered++] = tcp[h + i];
        s->rcv = advance(s->rcv, 1);
    }
    if (flag(flags, FIN) && s->rcv == advance(seq, size) && s->buffered < WINDOW) {
        s->rcv = advance(s->rcv, 1);
        s->eof = 1;
    }
    return tcp_acknowledge(s);
}

static int tcp_poll_one(struct knet_stream *s, int start, int timeout)
{
    int n = knet_link_read(&s->link, s->in, start, timeout);
    if (n < 0)
        return n;
    return knet_tcp_input(s, n);
}

static int tcp_send_wait(struct knet_stream *s, int flags, int count)
{
    int attempt, ret, timeout = 1200;
    long first = s->next;
    s->next = advance(first, count + flag(flags, SYN) + flag(flags, FIN));
    for (attempt = 0; attempt < 3; attempt++) {
        int start;
        ret = knet_tcp_emit(s, flags, s->una, count);
        if (ret)
            return ret;
        start = knet_clock();
        while (s->una != s->next) {
            ret = tcp_poll_one(s, start, timeout);
            if (ret == -ETIMEDOUT)
                break;
            if (ret)
                return ret;
        }
        if (s->una == s->next)
            return 0;
        if (count && first != s->una) {
            int i, skip = distance(s->una, first);
            count -= skip;
            for (i = 0; i < count; i++)
                s->out[40 + i] = s->out[40 + skip + i];
            first = s->una;
        }
        timeout *= 2;
    }
    return -ETIMEDOUT;
}

int knet_tcp_connect(struct knet_stream **out, struct knet_stats *stats,
                     const struct knet_peer *peer)
{
    struct knet_stream *s;
    int ret;
    if (peer->address < 0 || peer->address >= SEQ_SPACE ||
        peer->port <= 0 || peer->port > 65535)
        return -EINVAL;
    s = kzalloc(sizeof(*s), GFP_KERNEL);
    if (!s)
        return -ENOMEM;
    s->link.remote = peer->address;
    s->link.stats = stats;
    ret = knet_link_reserve(&s->link);
    if (ret) {
        kfree(s);
        return ret;
    }
    s->mss = TX_MSS;
    s->remote_port = peer->port;
    s->local_port = 49152 + k3_get_random_below(16384);
    s->next = k3_get_random_below(SEQ_SPACE);
    s->una = s->next;
    ret = tcp_send_wait(s, SYN, 0);
    if (ret) {
        knet_link_release(&s->link);
        kfree(s);
        return ret;
    }
    *out = s;
    return 0;
}

int knet_tcp_write(struct knet_stream *s, const char __user *p, size_t n)
{
    int i, ret;
    if (!n)
        return 0;
    if (s->error)
        return s->error;
    if (s->eof)
        return -EPIPE;
    if (!s->window)
        return -EAGAIN;
    if (n > s->mss)
        n = s->mss;
    if (n > s->window)
        n = s->window;
    if (copy_from_user(s->out + 40, p, n))
        return -EFAULT;
    for (i = 0; i < n; i++)
        if (s->out[40 + i] < 0 || s->out[40 + i] > 255)
            return -EINVAL;
    ret = tcp_send_wait(s, ACK + PSH, n);
    if (ret)
        s->error = ret;
    return ret ? ret : (int)n;
}

int knet_tcp_read(struct knet_stream *s, char __user *p, size_t n)
{
    int i, ret, start = knet_clock();
    if (s->error)
        return s->error;
    while (!s->buffered && !s->eof) {
        ret = tcp_poll_one(s, start, 8000);
        if (ret) {
            if (ret != -EINTR)
                s->error = ret;
            return ret;
        }
    }
    if (!s->buffered)
        return 0;
    if (n > s->buffered)
        n = s->buffered;
    if (copy_to_user(p, s->data, n))
        return -EFAULT;
    s->buffered -= n;
    for (i = 0; i < s->buffered; i++)
        s->data[i] = s->data[n + i];
    if (!s->eof)
        s->error = tcp_acknowledge(s);
    return n;
}

void knet_tcp_close(struct knet_stream *s)
{
    if (s->buffered || s->error) {
        if (s->error != -ECONNRESET)
            knet_tcp_emit(s, RST + ACK, s->next, 0);
    } else if (!tcp_send_wait(s, ACK + FIN, 0)) {
        int start = knet_clock();
        while (!s->eof && !s->buffered && !tcp_poll_one(s, start, 2400))
            continue;
        if (s->buffered)
            knet_tcp_emit(s, RST + ACK, s->next, 0);
    }
    knet_link_release(&s->link);
    kfree(s);
}
