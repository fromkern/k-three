/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_SOCKET_FLAGS_H
#define K3_SOCKET_FLAGS_H

#include <linux/net.h>
#include <linux/socket.h>
#include <asm/k3_open.h>

/* The low four bits of the published socket argument select a type.
 * T27 arithmetic can represent the complete type and both file selectors.
 * Do not narrow before validating, including on a negative argument. */
_Static_assert(SOCK_MAX <= SOCK_TYPE_MASK + 1 && SOCK_TYPE_MASK == 15 &&
               SOCK_CLOEXEC == O_CLOEXEC && SOCK_NONBLOCK == O_NONBLOCK &&
               SOCK_CLOEXEC % 16 == 0 && SOCK_NONBLOCK % 16 == 0 &&
               SOCK_CLOEXEC != SOCK_NONBLOCK, "socket type and open flags");

static inline int k3_sock_flags(int type)
{
    if (type < 0)
        return -EINVAL;
    return type - type % (SOCK_TYPE_MASK + 1);
}

static inline bool k3_sock_valid_flags(int flags)
{
    return flags >= 0 && !k3_abi_drop(k3_abi_drop(flags, SOCK_CLOEXEC), SOCK_NONBLOCK);
}

/* MSG_CMSG_COMPAT is zero on configurations without compat syscalls. */
static inline bool k3_msg_has(unsigned int flags, unsigned int selector)
{
    return selector && k3_abi_has(flags, selector);
}

static inline unsigned int k3_msg_drop(unsigned int flags, unsigned int selector)
{
    return selector ? k3_abi_drop(flags, selector) : flags;
}

static inline unsigned int k3_msg_user_send(unsigned int flags)
{
    flags = k3_abi_drop(flags, MSG_SPLICE_PAGES);
    flags = k3_abi_drop(flags, MSG_SENDPAGE_NOPOLICY);
    return k3_abi_drop(flags, MSG_SENDPAGE_DECRYPTED);
}

static inline unsigned int k3_msg_recv_control(unsigned int flags)
{
    return (k3_msg_has(flags, MSG_CMSG_CLOEXEC) ? MSG_CMSG_CLOEXEC : 0) +
           (k3_msg_has(flags, MSG_CMSG_COMPAT) ? MSG_CMSG_COMPAT : 0);
}

/* Union of two Linux file flag values. Only inspect the supplied selectors. */
static inline unsigned int k3_sock_merge_flags(unsigned int old, unsigned int extra)
{
    unsigned long selector = 1;

    while (extra) {
        if (extra % 2)
            old = k3_abi_enable(old, selector);
        extra /= 2;
        selector *= 2;
    }
    return old;
}

static inline bool k3_sock_timestamped(ktime_t stamp)
{
    return stamp.low || stamp.high;
}

/* SCM_TIMESTAMPING_PKTINFO, SO_MARK and SO_RXQ_OVFL are __u32 records.
 * As in Linux, counters exported through these fields wrap at 2^32. */
static inline __u32 k3_sock_cmsg32(unsigned int n)
{
    __u32 field;

    if (!k3_wire_put(field.octets, 4, 0, 32, n % 4294967296UL))
        __builtin_trap();
    return field;
}
#endif
