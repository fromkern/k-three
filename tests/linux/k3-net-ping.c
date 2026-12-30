/* SPDX-License-Identifier: GPL-2.0-only */
#include <net/ping.h>
#include <linux/udp.h>

static struct inet_sock inet;
static struct icmphdr header;
static struct net ns;

int k3_net_ping(void);
int k3_net_ping(void)
{
    unsigned int id, i;
    __be32 addr;

    k3_ping_write_id(&inet.inet_num, 0xabcd);
    id = k3_ping_read_id(&inet.inet_num);
    if (id != 0xabcd || inet.inet_num.octets[0] != 205 ||
        inet.inet_num.octets[1] != 171) return 1;
    inet.inet_sport = k3_put_be16(id);
    header.un.echo.id = inet.inet_sport;
    if (header.un.echo.id.octets[0] != 171 || header.un.echo.id.octets[1] != 205)
        return 2;
    header.type = k3_net_byte(ICMP_ECHO);
    if (!k3_ping_octets(&header, sizeof(header))) return 3;
    header.un.echo.sequence.octets[1] = 256;
    if (k3_ping_octets(&header, sizeof(header))) return 4;
    k3_ping_write_addr(&inet.inet_rcv_saddr, k3_put_be32(0x7f000001));
    addr = k3_ping_read_addr(&inet.inet_rcv_saddr);
    if (k3_get_be32(addr) != 0x7f000001) return 5;
    k3_ping_write_id(&inet.inet_num, 0);
    if (k3_ping_read_id(&inet.inet_num)) return 6;
    id = 65534;
    for (i = 0; i < 3; i++)
        id = k3_ping_next_id(id);
    if (id != 1 || k3_ping_next_id(65535) != 0) return 7;
    ns.hash_mix = k3_jhash_result(0xffffffffUL);
    if (udp_hashfn(&ns, 1, PING_HTABLE_MASK) != 0 ||
        udp_hashfn(&ns, 64, PING_HTABLE_MASK) != 63) return 8;
    inet.sk.sk_userlocks = SOCK_BINDADDR_LOCK | SOCK_BINDPORT_LOCK;
    if (!(inet.sk.sk_userlocks & SOCK_BINDADDR_LOCK) ||
        !(inet.sk.sk_userlocks & SOCK_BINDPORT_LOCK) ||
        (inet.sk.sk_userlocks & SOCK_CONNECT_BIND)) return 9;
    return 0;
}
