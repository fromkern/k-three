// SPDX-License-Identifier: EUPL-1.2
/* One outstanding exchange on a polled K3NIC. The link lock serializes
 * open file descriptions. No device cursor survives unlocking. */
#include <linux/errno.h>
#include <linux/mutex.h>
#include <linux/sched/signal.h>
#include <asm/io.h>
#include "knet_eth.h"

#define REG(n) ((volatile void *)(6141UL + (n)))
#define ETH_LEN 14
#define ETH_ARP 2054
#define ETH_IP 2048
#define MAC_LEN 6
#define ARP_LEN 28
static DEFINE_MUTEX(link_lock);
static struct knet_link *owner;
static const int mac[MAC_LEN] = { 2, 84, 39, 39, 0, 1 };
static const int broadcast[MAC_LEN] = { 255, 255, 255, 255, 255, 255 };
static int frame[ETH_LEN + KNET_ETH_MTU];

static int equal_cells(const int *a, const int *b, int n)
{
    int i;
    for (i = 0; i < n; i++)
        if (a[i] != b[i])
            return 0;
    return 1;
}

static void copy_cells(int *to, const int *from, int n)
{
    int i;
    for (i = 0; i < n; i++)
        to[i] = from[i];
}

static int knet_eth_send(const int *dest, int type, const int *data, int n)
{
    int i;
    k3_iowrite_word(0, REG(2));
    for (i = 0; i < MAC_LEN; i++)
        k3_iowrite_word(dest[i], REG(1));
    for (i = 0; i < MAC_LEN; i++)
        k3_iowrite_word(mac[i], REG(1));
    k3_iowrite_word(type / 256, REG(1));
    k3_iowrite_word(type % 256, REG(1));
    for (i = 0; i < n; i++)
        k3_iowrite_word(data[i], REG(1));
    for (i = ETH_LEN + n; i < 60; i++)
        k3_iowrite_word(0, REG(1));
    k3_iowrite_word(i, REG(2));
    return k3_ioread_word(REG(2)) == 1 ? 0 : -EIO;
}

static int knet_arp_send(int op, const int *dest, long target)
{
    int arp[ARP_LEN], i;
    knet_put16(arp, 1);
    knet_put16(arp + 2, ETH_IP);
    arp[4] = MAC_LEN;
    arp[5] = 4;
    knet_put16(arp + 6, op);
    copy_cells(arp + 8, mac, MAC_LEN);
    knet_put_address(arp + 14, KNET_HOST);
    for (i = 0; i < MAC_LEN; i++)
        arp[18 + i] = op == 1 ? 0 : dest[i];
    knet_put_address(arp + 24, target);
    return knet_eth_send(dest, ETH_ARP, arp, ARP_LEN);
}

static int knet_arp_input(int n, long target, int *neighbor)
{
    const int *arp = frame + ETH_LEN;
    int op;
    if (n < ETH_LEN + ARP_LEN || knet_get16(arp) != 1 ||
        knet_get16(arp + 2) != ETH_IP || arp[4] != MAC_LEN || arp[5] != 4 ||
        !equal_cells(arp + 8, frame + MAC_LEN, MAC_LEN) ||
        knet_address(arp + 24) != KNET_HOST)
        return 0;
    op = knet_get16(arp + 6);
    if (op == 1)
        return knet_arp_send(2, arp + 8, knet_address(arp + 14));
    if (op != 2 || !neighbor || knet_address(arp + 14) != target ||
        !equal_cells(arp + 18, mac, MAC_LEN) || !equal_cells(frame, mac, MAC_LEN))
        return 0;
    copy_cells(neighbor, arp + 8, MAC_LEN);
    return 1;
}

/* The low timer tryte wraps every 19683 ms. Both deadlines are shorter
 * than half a period. Also bound reads if the platform clock stalls. */
static int knet_eth_receive(int start, int timeout)
{
    int i, n;
    long elapsed = k3_ioread_word((const volatile void *)6004UL) - start;
    if (elapsed < 0)
        elapsed += 19683;
    if (elapsed >= timeout)
        return -ETIMEDOUT;
    if (signal_pending(current))
        return -EINTR;
    cond_resched();
    n = k3_ioread_word(REG(3));
    if (n < 0)
        return -EIO;
    if (!n)
        return 0;
    if (n < ETH_LEN || n > ETH_LEN + KNET_ETH_MTU) {
        k3_iowrite_word(0, REG(3));
        return 0;
    }
    for (i = 0; i < n; i++)
        frame[i] = k3_ioread_word(REG(4));
    if (frame[6] % 2 || (!equal_cells(frame, mac, MAC_LEN) &&
                          !equal_cells(frame, broadcast, MAC_LEN)))
        return 0;
    return n;
}

static int knet_resolve(long hop, int *neighbor)
{
    int i, n, start;
    int ret = knet_arp_send(1, broadcast, hop);
    if (ret)
        return ret;
    start = k3_ioread_word((const volatile void *)6004UL);
    for (i = 0; i < 531441; i++) {
        n = knet_eth_receive(start, 1500);
        if (n < 0)
            return n == -ETIMEDOUT ? -EHOSTUNREACH : n;
        if (n && knet_get16(frame + 12) == ETH_ARP) {
            ret = knet_arp_input(n, hop, neighbor);
            if (ret)
                return ret < 0 ? ret : 0;
        }
    }
    return -EHOSTUNREACH;
}

static int knet_validate(const int *ip, int n, int reply)
{
    const int *msg = ip + KNET_IP_LEN;
    int len = n - KNET_IP_LEN;
    int flags = knet_get16(ip + 6);
    if (ip[0] != 69 || (flags != 0 && flags != 16384))
        return -EOPNOTSUPP;
    if (knet_get16(ip + 2) != n || !ip[8] || knet_checksum(ip, KNET_IP_LEN))
        return -EBADMSG;
    if (ip[9] == KNET_ICMP) {
        if (msg[0] != (reply ? KNET_ECHO_REPLY : KNET_ECHO_REQUEST) || msg[1] ||
            knet_checksum(msg, len))
            return -EBADMSG;
        return 0;
    }
    if (ip[9] == KNET_TCP) {
        if (len < 20 || msg[12] / 16 < 5 || msg[12] / 16 * 4 > len ||
            knet_transport_checksum(ip, len))
            return -EBADMSG;
        return 0;
    }
    if (ip[9] != KNET_UDP)
        return -EPROTONOSUPPORT;
    if (!knet_get16(msg) || !knet_get16(msg + 2) || knet_get16(msg + 4) != len)
        return -EBADMSG;
    /* IPv4 allows a sender to omit UDP checksums. Require one on egress. */
    if (!knet_get16(msg + 6))
        return reply ? 0 : -EBADMSG;
    return knet_udp_checksum(ip, len) ? -EBADMSG : 0;
}

static int knet_eth_input(int *ip, int sent, int received)
{
    const int *reply = frame + ETH_LEN;
    const int *msg = ip + KNET_IP_LEN, *answer = reply + KNET_IP_LEN;
    int n;
    if (received < ETH_LEN + KNET_HEADERS || !equal_cells(frame, mac, MAC_LEN))
        return 0;
    n = knet_get16(reply + 2);
    if (n < KNET_HEADERS || n > KNET_MTU || n > received - ETH_LEN ||
        reply[9] != ip[9] ||
        knet_address(reply + 12) != knet_address(ip + 16) ||
        knet_address(reply + 16) != KNET_HOST || knet_validate(reply, n, 1))
        return 0;
    if (ip[9] == KNET_ICMP) {
        if (sent != n || !equal_cells(msg + 4, answer + 4, n - KNET_IP_LEN - 4))
            return 0;
    } else if (knet_get16(msg) != knet_get16(answer + 2) ||
               knet_get16(msg + 2) != knet_get16(answer))
        return 0;
    copy_cells(ip, reply, n);
    return n;
}

static int knet_exchange_locked(int *ip, int length, struct knet_stats *stats)
{
    int neighbor[MAC_LEN], i, start, ret;
    long dst = knet_address(ip + 16);
    long hop = dst / 256 == KNET_HOST / 256 ? dst : KNET_ROUTER;
    ret = knet_resolve(hop, neighbor);
    if (ret)
        return ret;
    ret = knet_eth_send(neighbor, ETH_IP, ip, length);
    if (ret)
        return ret;
    stats->tx_packets++;
    if (ip[9] == KNET_ICMP)
        stats->echo_requests++;
    start = k3_ioread_word((const volatile void *)6004UL);
    for (i = 0; i < 531441; i++) {
        int n = knet_eth_receive(start, 3500);
        if (n < 0)
            return n;
        if (!n)
            continue;
        if (knet_get16(frame + 12) == ETH_ARP) {
            ret = knet_arp_input(n, 0, NULL);
            if (ret < 0)
                return ret;
        } else if (knet_get16(frame + 12) == ETH_IP) {
            ret = knet_eth_input(ip, length, n);
            if (ret > 0) {
                stats->rx_packets++;
                if (ip[9] == KNET_ICMP)
                    stats->echo_replies++;
                return ret;
            }
        }
    }
    return -ETIMEDOUT;
}

static int route_invalid(long dst)
{
    if (k3_ioread_word(REG(0)) != 1 || dst < 16777216 || dst >= 3758096384L ||
        dst == KNET_HOST || (dst / 256 == KNET_HOST / 256 &&
                             (!(dst % 256) || dst % 256 == 255)))
        return 1;
    return 0;
}

int knet_eth_exchange(int *ip, int length, struct knet_stats *stats)
{
    int ret;
    if (route_invalid(knet_address(ip + 16)))
        return -ENETUNREACH;
    if (ip[9] == KNET_TCP)
        return -EPROTONOSUPPORT;
    if (knet_address(ip + 12) != KNET_HOST)
        return -EADDRNOTAVAIL;
    ret = knet_validate(ip, length, 0);
    if (ret)
        return ret;
    if (mutex_lock_interruptible(&link_lock))
        return -EINTR;
    ret = owner ? -EBUSY : knet_exchange_locked(ip, length, stats);
    mutex_unlock(&link_lock);
    return ret;
}

int knet_clock(void)
{
    return k3_ioread_word((const volatile void *)6004UL);
}

int knet_link_reserve(struct knet_link *link)
{
    int ret;
    long dst = link->remote;
    if (route_invalid(dst) || dst / 16777216 == 127)
        return -ENETUNREACH;
    if (mutex_lock_interruptible(&link_lock))
        return -EINTR;
    ret = owner ? -EBUSY : knet_resolve(dst / 256 == KNET_HOST / 256 ?
                                       dst : KNET_ROUTER, link->mac);
    if (!ret)
        owner = link;
    mutex_unlock(&link_lock);
    return ret;
}

void knet_link_release(struct knet_link *link)
{
    mutex_lock(&link_lock);
    if (owner == link)
        owner = NULL;
    mutex_unlock(&link_lock);
}

/* The owning file's mutex serializes callers. link_lock is never held
 * over a userspace return or a TCP wait. */
int knet_link_write(struct knet_link *link, const int *ip, int n)
{
    int ret;
    if (owner != link || n < 40 || n > KNET_ETH_MTU)
        return -EINVAL;
    ret = knet_eth_send(link->mac, ETH_IP, ip, n);
    if (!ret)
        link->stats->tx_packets++;
    return ret;
}

int knet_link_read(struct knet_link *link, int *ip, int start, int timeout)
{
    const int *payload = frame + ETH_LEN;
    int i;
    if (owner != link)
        return -EINVAL;
    for (i = 0; i < 531441; i++) {
        int len, n = knet_eth_receive(start, timeout);
        if (n < 0)
            return n;
        if (!n)
            continue;
        if (knet_get16(frame + 12) == ETH_ARP) {
            int ret = knet_arp_input(n, 0, NULL);
            if (ret < 0)
                return ret;
            continue;
        }
        if (n < ETH_LEN + 40 || knet_get16(frame + 12) != ETH_IP ||
            !equal_cells(frame, mac, MAC_LEN) || payload[9] != KNET_TCP)
            continue;
        len = knet_get16(payload + 2);
        if (len < 40 || len > n - ETH_LEN ||
            knet_address(payload + 12) != link->remote ||
            knet_address(payload + 16) != KNET_HOST || knet_validate(payload, len, 1))
            continue;
        copy_cells(ip, payload, len);
        link->stats->rx_packets++;
        return len;
    }
    return -ETIMEDOUT;
}
