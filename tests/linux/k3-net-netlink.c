/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/netdevice.h>
#include <net/netlink.h>

_Static_assert(NLMSG_HDRLEN == 16, "netlink header spans 16 octets");
_Static_assert(NLA_HDRLEN == 4, "netlink attribute header spans 4 octets");
_Static_assert(sizeof(struct netlink_skb_parms) <= sizeof(((struct sk_buff *)0)->cb),
               "netlink metadata fits skb control buffer");

static unsigned char stream[44];
static struct netlink_callback cb;

int k3_net_netlink(void);
int k3_net_netlink(void)
{
    struct nlmsghdr *msg = (struct nlmsghdr *)stream;
    struct nlmsghdr *next;
    struct nlattr *attr = (struct nlattr *)(stream + NLMSG_HDRLEN);
    struct nlattr *second;
    int left;
    u64 wide;
    s64 signed_wide;

    msg->nlmsg_len = k3_nl_encode32(25);
    msg->nlmsg_seq = k3_nl_encode32(4294967295UL);
    msg->nlmsg_flags = k3_nl_encode16(NLM_F_ECHO + NLM_F_REQUEST);
    if (!nlmsg_ok(msg, 25) || nlmsg_ok(msg, 24) || nlmsg_ok(msg, -1) ||
        !nlmsg_report(msg) || nlmsg_len(msg) != 9 ||
        NLMSG_PAYLOAD(msg, 1) != 5) return 61;
    left = sizeof(stream);
    next = nlmsg_next(msg, &left);
    if ((unsigned char *)next != stream + 28 || left != 16) return 62;
    left = sizeof(stream);
    if (NLMSG_NEXT(msg, left) != next || left != 16) return 63;
    next->nlmsg_len = k3_nl_encode32(15);
    if (NLMSG_OK(next, left)) return 64;
    next->nlmsg_len = k3_nl_encode32(16);
    if (!NLMSG_OK(next, left) || nlmsg_report(next)) return 65;
    next->nlmsg_len.octets[3] = 256;
    if (nlmsg_ok(next, left)) return 66;

    cb.prev_seq = 1;
    cb.seq = 2;
    nl_dump_check_consistent(&cb, msg);
    if (cb.prev_seq != 2 || msg->nlmsg_flags.octets[0] != 25) return 67;
    attr->nla_len = k3_nl_encode16(8);
    attr->nla_type = k3_nl_encode16(k3_nla_with_flag(16383, NLA_F_NESTED));
    if (!nla_ok(attr, 8) || nla_ok(attr, 7) || nla_type(attr) != 16383 ||
        nla_len(attr) != 4 || attr->nla_type.octets[1] != 191) return 68;
    *(u32 *)nla_data(attr) = msg->nlmsg_seq;
    wide = nla_get_uint(attr);
    signed_wide = nla_get_sint(attr);
    if (wide.octets[3] != 255 || wide.octets[4] != 0 ||
        signed_wide.octets[4] != 255 || signed_wide.octets[7] != 255) return 69;
    left = 9;
    second = nla_next(attr, &left);
    if (left != 1 || nla_ok(second, left) ||
        (unsigned char *)second != stream + 24) return 70;
    attr->nla_type = k3_nl_encode16(k3_nla_with_flag(16385, NLA_F_NET_BYTEORDER));
    if (nla_type(attr) != 1 || attr->nla_type.octets[1] != 64) return 71;
    attr->nla_type.octets[0] = 256;
    if (nla_ok(attr, 8)) return 72;
    return 0;
}
