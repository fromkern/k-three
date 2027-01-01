/* SPDX-License-Identifier: EUPL-1.2 */
#include "ping.h"
#include "ku_system.h"
#include <asm/k3_knet.h>
#include <asm/k3_process.h>

#define KNET_ENETUNREACH 101
#define KNET_O_RDWR 2

long knet_parse_address(const char *p)
{
    long address = 0;
    int i;
    for (i = 0; i < 4; i++) {
        int value = 0, digits = 0;
        while (*p >= '0' && *p <= '9') {
            if (++digits > 3 || (digits > 1 && !value))
                return -1;
            value = value * 10 + *p - '0';
            p++;
        }
        if (!digits || value > 255 || (i < 3 ? *p != '.' : *p != 0))
            return -1;
        address = address * 256 + value;
        p++;
    }
    return address;
}

static int ping_error(const struct tr_io *io, const char *reason, int status)
{
    tr_write_all(io, 2, reason, tr_strlen(reason));
    return status;
}

static void ping_request(int *ip, int n, long dst, int id, int seq)
{
    int i;
    int *icmp = ip + KNET_IP_LEN;
    knet_ipv4_header(ip, n, seq, dst / 16777216 == 127 ? KNET_LOCAL : KNET_HOST, dst);
    icmp[0] = KNET_ECHO_REQUEST;
    icmp[1] = 0;
    knet_put16(icmp + 2, 0);
    knet_put16(icmp + 4, id);
    knet_put16(icmp + 6, seq);
    for (i = KNET_HEADERS; i < n; i++)
        ip[i] = (id + 27 * i + seq) % 256;
    knet_put16(icmp + 2, knet_checksum(icmp, n - KNET_IP_LEN));
}

static int ping_matches(const int *request, const int *reply, int n)
{
    int i;
    const int *icmp = reply + KNET_IP_LEN;
    for (i = 0; i < n; i++)
        if (reply[i] < 0 || reply[i] > 255)
            return 0;
    if (reply[0] != 69 || knet_get16(reply + 2) != n ||
        (knet_get16(reply + 6) != 0 && knet_get16(reply + 6) != 16384) || !reply[8] || reply[9] != KNET_ICMP ||
        knet_checksum(reply, KNET_IP_LEN) ||
        knet_address(reply + 12) != knet_address(request + 16) ||
        knet_address(reply + 16) != knet_address(request + 12) ||
        icmp[0] != KNET_ECHO_REPLY || icmp[1] ||
        knet_checksum(icmp, n - KNET_IP_LEN))
        return 0;
    /* Identifier, sequence number and the entire challenge must match. */
    for (i = KNET_IP_LEN + 4; i < n; i++)
        if (reply[i] != request[i])
            return 0;
    return 1;
}

static int ping_session(const struct tr_io *io, long fd, long dst, int count,
                        int size, int verbose)
{
    int sent = 0, received = 0, seq, i;
    int request[KNET_MTU], reply[KNET_MTU];
    int n = KNET_HEADERS + size;
    long pid = tr_getpid();
    struct ku_report out;
    struct knet_stats stats;

    if (pid < 0)
        return ping_error(io, "ping: getpid failed\n", 1);
    for (seq = 1; seq <= count; seq++) {
        long start = tr_syscall(__NR_k3_uptime, 0, 0, 0);
        long result, stop;
        int id = (pid + (start < 0 ? 0 : start % 65536)) % 65536;
        ping_request(request, n, dst, id, seq);
        result = tr_syscall(__NR_write, fd, (long)request, n);
        if (result == -KNET_ENETUNREACH)
            return ping_error(io, "ping: network unreachable\n", 1);
        if (result == -110)
            return ping_error(io, "ping: echo timed out\n", 1);
        if (result == -113)
            return ping_error(io, "ping: ARP resolution failed\n", 1);
        if (result != n)
            return ping_error(io, "ping: KNet transmit failed\n", 1);
        sent++;
        result = tr_syscall(__NR_read, fd, (long)reply, KNET_MTU);
        stop = tr_syscall(__NR_k3_uptime, 0, 0, 0);
        if (result != n || !ping_matches(request, reply, n))
            return ping_error(io, "ping: missing or invalid echo reply\n", 1);
        received++;
        out.used = 0;
        ku_number(&out, n - KNET_IP_LEN);
        ku_add(&out, " bytes from ");
        for (i = 12; i < 16; i++) {
            if (i != 12)
                ku_add(&out, ".");
            ku_number(&out, reply[i]);
        }
        ku_add(&out, ": icmp_seq=");
        ku_number(&out, knet_get16(reply + KNET_IP_LEN + 6));
        ku_add(&out, " ttl=");
        ku_number(&out, reply[8]);
        if (start >= 0 && stop == start)
            ku_add(&out, " time<1 tick");
        else if (start >= 0 && stop > start) {
            ku_add(&out, " time=");
            ku_number(&out, stop - start);
            ku_add(&out, " ms");
        }
        ku_add(&out, "\n");
        if (ku_flush(io, &out))
            return 1;
    }
    out.used = 0;
    ku_number(&out, sent);
    ku_add(&out, sent == 1 ? " packet transmitted, " : " packets transmitted, ");
    ku_number(&out, received);
    ku_add(&out, " received\n");
    if (verbose) {
        if (tr_syscall(__NR_ioctl, fd, KNET_STATS, (long)&stats))
            return ping_error(io, "ping: KNet statistics unavailable\n", 1);
        ku_add(&out, dst / 16777216 == 127 ? "lo tx=" : "eth0 tx=");
        ku_number(&out, stats.tx_packets);
        ku_add(&out, " rx=");
        ku_number(&out, stats.rx_packets);
        ku_add(&out, " requests=");
        ku_number(&out, stats.echo_requests);
        ku_add(&out, " replies=");
        ku_number(&out, stats.echo_replies);
        ku_add(&out, "\n");
    }
    return ku_flush(io, &out);
}

int knet_ping(const struct tr_io *io, int argc, char **argv)
{
    long count = 1, size = 56, dst, fd;
    int i = 1, status, verbose = 0;
    const char *usage = "usage: ping [-v] [-c 1..81] [-s 0..701] IPv4\n";

    while (i < argc - 1) {
        const char *flag = argv[i++];
        if (!tr_strcmp(flag, "-v"))
            verbose = 1;
        else if (!tr_strcmp(flag, "-c") && i < argc - 1) {
            if (tr_parse_long(argv[i++], &count) || count < 1 || count > 81)
                return ping_error(io, usage, 2);
        } else if (!tr_strcmp(flag, "-s") && i < argc - 1) {
            if (tr_parse_long(argv[i++], &size) || size < 0 || size > KNET_MTU - KNET_HEADERS)
                return ping_error(io, usage, 2);
        } else
            return ping_error(io, usage, 2);
    }
    if (i != argc - 1)
        return ping_error(io, usage, 2);
    dst = knet_parse_address(argv[i]);
    if (dst < 0)
        return ping_error(io, usage, 2);
    fd = tr_open(KNET_DEVICE, KNET_O_RDWR, 0);
    if (fd < 0)
        return ping_error(io, "ping: cannot open /dev/knet\n", 1);
    status = ping_session(io, fd, dst, count, size, verbose);
    if (tr_syscall(__NR_close, fd, 0, 0))
        return ping_error(io, "ping: close failed\n", 1);
    return status;
}
