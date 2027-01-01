/* SPDX-License-Identifier: EUPL-1.2 */
/* A single recursive IN A query. All DNS offsets are relative to the
 * first octet after the UDP header. No host resolver participates. */
#include "ping.h"
#include "ku_system.h"
#include <asm/k3_knet.h>
#include <asm/k3_process.h>

#define DNS_LIMIT 512
#define DNS_NAME 255
#define DNS_PORT 53

static int fail_dns(const struct tr_io *io, const char *message, int status)
{
    tr_write_all(io, 2, message, tr_strlen(message));
    return status;
}

static int lower_ascii(int c)
{
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

static int dns_query(int *packet, const char *host, long server, const struct knet_flow *flow)
{
    int *udp = packet + KNET_IP_LEN, *dns = packet + KNET_HEADERS;
    int i, start, p = 12, n, sum;
    for (i = 0; i < 12; i++)
        dns[i] = 0;
    knet_put16(dns, flow->id);
    dns[2] = 1;
    dns[5] = 1;
    if (!*host)
        return 0;
    while (*host) {
        start = p++;
        while (*host && *host != '.') {
            int c = lower_ascii(*host++);
            if (p - start > 63 || p >= 12 + DNS_NAME - 1 ||
                !((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'))
                return 0;
            dns[p++] = c;
        }
        if (p == start + 1 || dns[start+1] == '-' || dns[p-1] == '-')
            return 0;
        dns[start] = p - start - 1;
        if (*host)
            host++;
    }
    dns[p++] = 0;
    knet_put16(dns + p, 1);
    knet_put16(dns + p + 2, 1);
    n = KNET_HEADERS + p + 4;
    knet_ip_header(packet, n, flow->id, KNET_HOST, server, KNET_UDP);
    knet_put16(udp, flow->port);
    knet_put16(udp + 2, DNS_PORT);
    knet_put16(udp + 4, n - KNET_IP_LEN);
    knet_put16(udp + 6, 0);
    sum = knet_udp_checksum(packet, n - KNET_IP_LEN);
    knet_put16(udp + 6, sum ? sum : 65535);
    return n;
}

/* Expand to canonical length-prefixed labels. Only backward pointers are
 * legal. Each jump lowers the boundary for subsequent reads. */
static int dns_name(const int *dns, int n, int p, int *name)
{
    int next = 0, used = 0;
    while (p < n) {
        int len = dns[p++];
        if (len >= 192) {
            int offset;
            if (p >= n)
                return -1;
            offset = (len - 192) * 256 + dns[p];
            if (offset < 12 || offset >= p - 1)
                return -1;
            if (!next)
                next = p + 1;
            n = p - 1;
            p = offset;
            continue;
        }
        if (len > 63 || p + len > n || used + len >= DNS_NAME)
            return -1;
        name[used++] = len;
        if (!len)
            return next ? next : p;
        while (len-- > 0)
            name[used++] = lower_ascii(dns[p++]);
    }
    return -1;
}

static int same_name(const int *a, const int *b)
{
    int p = 0;
    while (a[p] == b[p]) {
        int len = a[p++];
        if (!len)
            return 1;
        while (len-- > 0) {
            if (a[p] != b[p])
                return 0;
            p++;
        }
    }
    return 0;
}

/* Match the original question and follow in-order CNAME records only. */
static int dns_answer(const int *dns, int n, const int *query, int qlen)
{
    int want[DNS_NAME], owner[DNS_NAME], i, p;
    if (n < 12 || n > DNS_LIMIT || knet_get16(dns) != knet_get16(query) ||
        dns[2] < 128 || dns[2] >= 136 || dns[2] / 2 % 2 || dns[3] % 16 ||
        knet_get16(dns + 4) != 1 || dns_name(query, qlen, 12, want) < 0)
        return -1;
    p = dns_name(dns, n, 12, owner);
    if (p < 0 || p + 4 > n || !same_name(want, owner) ||
        knet_get16(dns + p) != 1 || knet_get16(dns + p + 2) != 1)
        return -1;
    p += 4;
    for (i = 0; i < knet_get16(dns + 6); i++) {
        int type, cls, len;
        p = dns_name(dns, n, p, owner);
        if (p < 0 || p + 10 > n)
            return -1;
        type = knet_get16(dns + p);
        cls = knet_get16(dns + p + 2);
        len = knet_get16(dns + p + 8);
        p += 10;
        if (len > n - p)
            return -1;
        if (cls == 1 && same_name(want, owner)) {
            if (type == 1 && len == 4)
                return p;
            if (type == 5 && dns_name(dns, p + len, p, want) != p + len)
                return -1;
        }
        p += len;
    }
    return -1;
}

int knet_lookup(const struct tr_io *io, long fd, const char *host, long server,
                long *address)
{
    struct knet_flow flow;
    int query[KNET_MTU], response[KNET_MTU];
    int n, got, offset;
    if (tr_syscall(__NR_ioctl, fd, KNET_FLOW, (long)&flow))
        return fail_dns(io, "dns: no query identifier\n", 1);
    n = dns_query(query, host, server, &flow);
    if (!n)
        return fail_dns(io, "dns: invalid host name\n", 2);
    got = tr_syscall(__NR_write, fd, (long)query, n);
    if (got == -101)
        return fail_dns(io, "dns: network unreachable\n", 1);
    if (got == -110)
        return fail_dns(io, "dns: query timed out\n", 1);
    if (got != n)
        return fail_dns(io, "dns: KNet transmit failed\n", 1);
    got = tr_syscall(__NR_read, fd, (long)response, KNET_MTU);
    if (got < KNET_HEADERS + 12 || response[9] != KNET_UDP ||
        knet_address(response + 12) != server ||
        knet_address(response + 16) != KNET_HOST ||
        knet_get16(response + 20) != DNS_PORT || knet_get16(response + 22) != flow.port)
        return fail_dns(io, "dns: invalid UDP reply\n", 1);
    offset = dns_answer(response + KNET_HEADERS, got - KNET_HEADERS,
                        query + KNET_HEADERS, n - KNET_HEADERS);
    if (offset < 0)
        return fail_dns(io, "dns: no matching A record\n", 1);
    *address = knet_address(response + KNET_HEADERS + offset);
    return 0;
}

static int dns_result(const struct tr_io *io, const char *host, long address)
{
    struct ku_report out;
    int octets[4], i;
    knet_put_address(octets, address);
    out.used = 0;
    ku_add(&out, host);
    ku_add(&out, " A ");
    for (i = 0; i < 4; i++) {
        if (i)
            ku_add(&out, ".");
        ku_number(&out, octets[i]);
    }
    ku_add(&out, "\n");
    return ku_flush(io, &out);
}

int knet_dns(const struct tr_io *io, int argc, char **argv)
{
    long fd, server, address;
    int status;
    if (argc < 2 || argc > 3)
        return fail_dns(io, "usage: dns NAME [SERVER]\n", 2);
    server = knet_parse_address(argc == 3 ? argv[2] : "1.1.1.1");
    if (server < 0 || server / 16777216 == 127)
        return fail_dns(io, "dns: invalid server address\n", 2);
    fd = tr_open(KNET_DEVICE, 2, 0);
    if (fd < 0)
        return fail_dns(io, "dns: cannot open /dev/knet\n", 1);
    status = knet_lookup(io, fd, argv[1], server, &address);
    if (tr_syscall(__NR_close, fd, 0, 0))
        return fail_dns(io, "dns: close failed\n", 1);
    return status ? status : dns_result(io, argv[1], address);
}
