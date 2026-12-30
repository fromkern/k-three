/* SPDX-License-Identifier: GPL-2.0-only */
#include <net/sock.h>
#include <linux/sockios.h>
#include <asm/k3_socket_flags.h>

int k3_net_sockflags(void);
int k3_net_sockflags(void)
{
    int file = SOCK_NONBLOCK + SOCK_CLOEXEC;
    unsigned int msg = MSG_DONTWAIT + MSG_EOR + MSG_CMSG_CLOEXEC;
    unsigned int internal = MSG_SPLICE_PAGES + MSG_SENDPAGE_NOPOLICY +
                            MSG_SENDPAGE_DECRYPTED;
    __u32 field;
    ktime_t stamp = { 0, 0 };

    if (k3_sock_flags(SOCK_DGRAM + file) != file ||
        !k3_sock_valid_flags(file) || !k3_sock_valid_flags(0) ||
        k3_sock_flags(SOCK_STREAM) != 0)
        return 1;
    if (k3_sock_valid_flags(k3_sock_flags(-1)) ||
        k3_sock_valid_flags(k3_sock_flags(SOCK_RAW + file + 16)) ||
        k3_sock_valid_flags(4294967296UL))
        return 2;
    if (k3_sock_merge_flags(SOCK_NONBLOCK, file) != file ||
        k3_sock_merge_flags(file, 0) != file ||
        k3_sock_merge_flags(file, SOCK_CLOEXEC + 1) != file + 1)
        return 3;
    if (k3_msg_user_send(internal + msg) != msg ||
        k3_msg_drop(msg, MSG_EOR) != msg - MSG_EOR ||
        k3_msg_recv_control(msg) != MSG_CMSG_CLOEXEC ||
        k3_msg_has(msg, 0) || k3_msg_drop(msg, 0) != msg)
        return 4;
    field = k3_sock_cmsg32(4294967297UL);
    if (k3_b2_load((const u8 *)&field) != 1)
        return 5;
    field = k3_sock_cmsg32(4294967295UL);
    if (k3_b2_load((const u8 *)&field) != 4294967295UL)
        return 6;
    if (k3_sock_timestamped(stamp))
        return 7;
    stamp.high = 1;
    if (!k3_sock_timestamped(stamp))
        return 8;
    if (_IOC_SIZE(SIOCGSTAMP_NEW) != 16 || _IOC_SIZE(SIOCGSTAMPNS_NEW) != 16)
        return 9;
    return 0;
}
