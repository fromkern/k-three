/* SPDX-License-Identifier: GPL-2.0-only */
#include <net/dst.h>
#include <net/fib_rules.h>

static struct dst_entry route;
static u32 metrics[RTAX_MAX];
static unsigned long addresses[] = {
    0, 1, 2, 3, 3812798742493UL, 3812798742494UL, 7625597484986UL
};

int k3_net_dst(void);
int k3_net_dst(void)
{
    unsigned long irq = arch_local_save_flags();
    int flags = DST_METRICS_READ_ONLY | DST_METRICS_REFCOUNTED;
    int i;
    for (i = 0; i < 7; i++) {
        u32 *address = (u32 *)addresses[i];
        __k3_s54 before = k3_dst_metrics_ref(address, flags);
        __k3_s54 after = k3_dst_metrics_ref(metrics, 0);
        __k3_s54 expected = k3_dst_metrics_ref(address, DST_METRICS_READ_ONLY);

        k3_atomic54_set(&route._metrics, before);
        if (!dst_metrics_read_only(&route) || DST_METRICS_PTR(&route) != address)
            return 111;
        /* Matching only the pointer could incorrectly release the old ref. */
        if (k3_atomic54_try_cmpxchg(&route._metrics, &expected, after) ||
            expected.high != flags || __DST_METRICS_PTR(expected) != address)
            return 112;
        if (!k3_atomic54_try_cmpxchg(&route._metrics, &expected, after) ||
            dst_metrics_read_only(&route) || dst_metrics_ptr(&route) != metrics)
            return 113;
    }
    dst_init_metrics(&route, metrics, false);
    dst_metric_set(&route, RTAX_LOCK, 4);
    if (dst_metric_locked(&route, RTAX_MTU) != 4 ||
        dst_metric_locked(&route, RTAX_WINDOW)) return 114;
    dst_metric_set(&route, RTAX_FEATURES, DST_FEATURE_ECN_CA + RTAX_FEATURE_TCP_USEC_TS);
    if (dst_feature(&route, DST_FEATURE_ECN_MASK) != DST_FEATURE_ECN_CA ||
        dst_feature(&route, RTAX_FEATURE_MASK) != 16) return 115;
    dst_metric_set(&route, RTAX_MTU, 65535);
    if (dst_metric_raw(&route, RTAX_MTU) != 65535 ||
        metrics[RTAX_MTU-1].octets[1] != 255) return 116;
    if (arch_local_save_flags() != irq) return 117;
    return 0;
}

int k3_net_fib(void);
int k3_net_fib(void)
{
    struct fib_rule_port_range range;
    struct fib_rule_port_range copy;
    u16 wildcard = k3_nl_encode16(0);
    u16 mask = k3_nl_encode16(0xf00f);

    range.start = k3_nl_encode16(0x12ab);
    range.end = k3_nl_encode16(0x12ff);
    copy = range;
    if (!fib_rule_port_range_valid(&range) || !fib_rule_port_is_range(&range) ||
        !fib_rule_port_range_compare(&range, &copy)) return 121;
    if (!fib_rule_port_match(&range, wildcard, k3_put_be16(0x12ab)) ||
        !fib_rule_port_match(&range, wildcard, k3_put_be16(0x12ff)) ||
        fib_rule_port_match(&range, wildcard, k3_put_be16(0x1300))) return 122;
    if (!fib_rule_port_match(&range, mask, k3_put_be16(0x1ffb)) ||
        fib_rule_port_match(&range, mask, k3_put_be16(0x12aa))) return 123;
    range.start = k3_nl_encode16(0);
    if (fib_rule_port_range_valid(&range) || fib_rule_port_range_compare(&range, &copy) ||
        !fib_rule_port_match(&range, wildcard, k3_put_be16(0xffff))) return 124;
    range.start = copy.start;
    range.end = k3_nl_encode16(65535);
    if (fib_rule_port_range_valid(&range)) return 125;
    range.end = k3_nl_encode16(1);
    if (fib_rule_port_range_valid(&range)) return 126;
    return 0;
}
