/* SPDX-License-Identifier: GPL-2.0-only */
#include <net/inet_hashtables.h>
#include <net/raw.h>

static struct sock sk;
static struct inet_hashinfo tables;
static struct inet_listen_hashbucket listeners[9];
static struct inet_ehash_bucket established[9];
static spinlock_t locks[3];
static struct net ns;

int k3_net_inet(void);
int k3_net_inet(void)
{
    __be32 src = k3_put_be32(0x7f000001);
    __be32 dst = k3_put_be32(0xc0000201);
    __be16 remote = k3_put_be16(0x1234);
    INET_ADDR_COOKIE(cookie, src, dst);
    __portpair ports = INET_COMBINED_PORTS(remote, k3_inet_local_port(k3_put_be16(0xabcd)));
    unsigned int raw;
    sk.sk_daddr = src;
    sk.sk_rcv_saddr = dst;
    sk.sk_dport = remote;
    sk.sk_num.octets[0] = 0xcd;
    sk.sk_num.octets[1] = 0xab;
    if (k3_inet_port_number(sk.sk_num) != 0xabcd) return 7;
    if (!k3_inet_tuple_matches(&sk, cookie, ports) || !inet_use_hash2_on_bind(&sk))
        return 1;
    sk.sk_num.octets[1]++;
    if (k3_inet_tuple_matches(&sk, cookie, ports)) return 2;
    sk.sk_num.octets[1]--;
    sk.sk_rcv_saddr = k3_put_be32(0);
    if (k3_inet_tuple_matches(&sk, cookie, ports) || inet_use_hash2_on_bind(&sk))
        return 3;
    tables.lhash2 = listeners;
    tables.lhash2_mask = 8;
    tables.ehash = established;
    tables.ehash_mask = 8;
    tables.ehash_locks = locks;
    tables.ehash_locks_mask = 2;
    if (inet_lhash2_bucket(&tables, k3_jhash_result(0xffffffff)) != listeners + 3 ||
        inet_ehash_bucket(&tables, 17) != established + 8 ||
        inet_ehash_lockp(&tables, 17) != locks + 2) return 4;
    ns.hash_mix = k3_jhash_result(0xffffffff);
    if (inet_bhashfn(&ns, 5, 9) != 4) return 5;
    raw = raw_hashfunc(&ns, 1);
    if (raw >= RAW_HTABLE_SIZE || raw != hash_long(0xfffffffe, RAW_HTABLE_LOG))
        return 6;
    return 0;
}
