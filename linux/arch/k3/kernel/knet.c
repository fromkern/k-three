// SPDX-License-Identifier: EUPL-1.2
/* KNet endpoints for the T27 initramfs. Each open owns a single in-flight
 * datagram. The synchronous interface needs neither a worker nor IRQs. */
#include <linux/init.h>
#include <linux/fs.h>
#include <linux/init_syscalls.h>
#include <linux/slab.h>
#include <linux/random.h>
#include <linux/mutex.h>
#include <linux/uaccess.h>
#include "knet_tcp.h"
#include "knet_crypto.h"

struct knet_endpoint {
    struct mutex lock;
    struct knet_stats stats;
    struct knet_stream *stream;
    int pending;
    int packet[KNET_MTU];
};

/* No default route. The local link owns unicast addresses on 127/8. */
static int knet_local(long addr)
{
    return addr >= KNET_LOCAL && addr < 2147483647L;
}

/* Consume the packet in place. An accepted request gives ownership of
 * its payload to a fresh outbound reply, which must traverse lo again. */
enum knet_action { KNET_DELIVER, KNET_TRANSMIT };

static int knet_icmp_input(struct knet_endpoint *ep, int n, int returning)
{
    int *ip = ep->packet;
    int *icmp = ip + KNET_IP_LEN;
    int length = n - KNET_IP_LEN;
    long src = knet_address(ip + 12), dst = knet_address(ip + 16);

    if (knet_checksum(icmp, length) || icmp[1])
        return -EBADMSG;
    if (returning) {
        if (icmp[0] != KNET_ECHO_REPLY || dst != KNET_LOCAL)
            return -EBADMSG;
        ep->stats.echo_replies++;
        ep->pending = n;
        return KNET_DELIVER;
    }
    if (icmp[0] != KNET_ECHO_REQUEST)
        return -EOPNOTSUPP;
    ep->stats.echo_requests++;
    icmp[0] = KNET_ECHO_REPLY;
    knet_put16(icmp + 2, 0);
    knet_put16(icmp + 2, knet_checksum(icmp, length));
    knet_ipv4_header(ip, n, ep->stats.echo_requests % 65536, dst, src);
    return KNET_TRANSMIT;
}

static int knet_ipv4_input(struct knet_endpoint *ep, int n, int returning)
{
    int *ip = ep->packet;
    int flags = knet_get16(ip + 6);

    ep->stats.rx_packets++;
    if (ip[0] / 16 != 4 || ip[0] % 16 < 5 || knet_get16(ip + 2) != n || !ip[8])
        return -EBADMSG;
    if (ip[0] % 16 != 5 || (flags != 0 && flags != 16384))
        return -EOPNOTSUPP;
    if (knet_checksum(ip, KNET_IP_LEN))
        return -EBADMSG;
    if (ip[9] != KNET_ICMP)
        return -EPROTONOSUPPORT;
    return knet_icmp_input(ep, n, returning);
}

/* Loopback transfers the owned buffer directly into local IPv4 input.
 * Iterate on generated traffic rather than recursing on the kernel stack. */
static int knet_lo_xmit(struct knet_endpoint *ep, int n, int returning)
{
    ep->stats.tx_packets++;
    return knet_ipv4_input(ep, n, returning);
}

static int knet_ipv4_output(struct knet_endpoint *ep, int n)
{
    int i, action, returning = 0;
    for (i = 0; i < n; i++)
        if (ep->packet[i] < 0 || ep->packet[i] > 255)
            return -EINVAL;
    if (knet_address(ep->packet + 16) / 16777216 != 127) {
        int received = knet_eth_exchange(ep->packet, n, &ep->stats);
        if (received < 0)
            return received;
        ep->pending = received;
        return KNET_DELIVER;
    }
    if (knet_address(ep->packet + 12) != KNET_LOCAL)
        return -EADDRNOTAVAIL;

    for (;;) {
        if (!knet_local(knet_address(ep->packet + 16)))
            return -ENETUNREACH;
        action = knet_lo_xmit(ep, n, returning);
        if (action != KNET_TRANSMIT)
            return action;
        returning = 1;
    }
}

static ssize_t knet_write(struct file *file, const char __user *p, size_t n, loff_t *pos)
{
    struct knet_endpoint *ep = file->private_data;
    int ret;
    mutex_lock(&ep->lock);
    if (ep->stream) {
        ret = knet_tcp_write(ep->stream, p, n);
        mutex_unlock(&ep->lock);
        return ret;
    }
    if (n < KNET_HEADERS || n > KNET_MTU)
        ret = -EMSGSIZE;
    else if (ep->pending)
        ret = -EAGAIN;
    else if (copy_from_user(ep->packet, p, n))
        ret = -EFAULT;
    else
        ret = knet_ipv4_output(ep, n);
    mutex_unlock(&ep->lock);
    return ret ? ret : (ssize_t)n;
}

static ssize_t knet_read(struct file *file, char __user *p, size_t n, loff_t *pos)
{
    struct knet_endpoint *ep = file->private_data;
    int ret;
    if (!n)
        return 0;
    mutex_lock(&ep->lock);
    if (ep->stream)
        ret = knet_tcp_read(ep->stream, p, n);
    else if (!ep->pending)
        ret = -EAGAIN;
    else if (n < ep->pending)
        ret = -EMSGSIZE;
    else if (copy_to_user(p, ep->packet, ep->pending))
        ret = -EFAULT;
    else {
        ret = ep->pending;
        ep->pending = 0;
    }
    mutex_unlock(&ep->lock);
    return ret;
}

static long knet_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
    struct knet_endpoint *ep = file->private_data;
    int ret;
    if (cmd == KNET_CRYPTO)
        return knet_crypto_call(arg);
    if (cmd == KNET_CONNECT) {
        struct knet_peer peer;
        if (!k3_fmode_has(&file->f_mode, FMODE_READ) ||
            !k3_fmode_has(&file->f_mode, FMODE_WRITE))
            return -EBADF;
        if (copy_from_user(&peer, (void __user *)arg, sizeof(peer)))
            return -EFAULT;
        mutex_lock(&ep->lock);
        if (ep->stream)
            ret = -EISCONN;
        else if (ep->pending)
            ret = -EBUSY;
        else
            ret = knet_tcp_connect(&ep->stream, &ep->stats, &peer);
        mutex_unlock(&ep->lock);
        return ret;
    }
    if (cmd == KNET_FLOW) {
        struct knet_flow flow;
        long seq;
        ret = knet_random_flow(&flow.port, &seq);
        if (ret < 0)
            return ret;
        if (ret)
            flow.id = seq % 65536;
        else {
            flow.id = k3_get_random_below(65536);
            flow.port = 49152 + k3_get_random_below(16384);
        }
        return copy_to_user((void __user *)arg, &flow, sizeof(flow)) ? -EFAULT : 0;
    }
    if (cmd != KNET_STATS)
        return -ENOIOCTLCMD;
    mutex_lock(&ep->lock);
    ret = copy_to_user((void __user *)arg, &ep->stats, sizeof(ep->stats));
    mutex_unlock(&ep->lock);
    return ret ? -EFAULT : 0;
}

static int knet_open(struct inode *inode, struct file *file)
{
    struct knet_endpoint *ep;
    int ret = nonseekable_open(inode, file);
    if (ret)
        return ret;
    ep = kzalloc(sizeof(*ep), GFP_KERNEL);
    if (!ep)
        return -ENOMEM;
    mutex_init(&ep->lock);
    file->private_data = ep;
    return 0;
}

static int knet_release(struct inode *inode, struct file *file)
{
    struct knet_endpoint *ep = file->private_data;
    if (ep->stream)
        knet_tcp_close(ep->stream);
    kfree(ep);
    return 0;
}

static const struct file_operations knet_ops = {
    .open = knet_open,
    .release = knet_release,
    .read = knet_read,
    .write = knet_write,
    .unlocked_ioctl = knet_ioctl,
};

static int __init knet_init(void)
{
    int major = __register_chrdev(0, 0, 1, "knet", &knet_ops);
    int ret;
    if (major < 0)
        return major;
    ret = init_mknod(KNET_DEVICE, S_IFCHR + S_IRUSR + S_IWUSR,
                     new_encode_dev(MKDEV(major, 0)));
    if (ret)
        __unregister_chrdev(major, 0, 1, "knet");
    return ret;
}
device_initcall(knet_init);
