/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/irq.h>
#include <linux/msi.h>
#include <linux/u64_stats_sync.h>

DEFINE_GUARD(k3_sync_test, int *, ++*_T, --*_T)

static int check_guard(int *depth)
{
    scoped_guard(k3_sync_test, depth) {
        if (*depth != 1)
            return 0;
        return 42;
    }
    return 0;
}

int k3_boot_sync_ops(void);
int k3_boot_sync_ops(void)
{
    int depth = 0;
    if (check_guard(&depth) != 42 || depth)
        return 1;
    scoped_guard(k3_sync_test, &depth) {
        if (depth != 1)
            return 2;
        continue;
    }
    if (depth)
        return 3;
    scoped_guard(k3_sync_test, &depth) {
        break;
    }
    if (depth)
        return 4;

    struct msi_msg msg = {};
    msi_msg_set_addr(NULL, &msg, 4294967296UL + 65539UL);
    if (msg.address_lo.octets[0] != 3 || msg.address_lo.octets[1] ||
        msg.address_lo.octets[2] != 1 || msg.address_lo.octets[3] ||
        msg.address_hi.octets[0] != 1 || msg.address_hi.octets[1] ||
        msg.address_hi.octets[2] || msg.address_hi.octets[3])
        return 5;

    struct u64_stats_sync sync;
    u64_stats_t stat;
    unsigned long prior = arch_local_irq_save();
    int count = preempt_count();
    u64_stats_init(&sync);
    __k3_u54 max = { 7625597484986UL, 7625597484986UL };
    u64_stats_set(&stat, max);
    unsigned int seq = u64_stats_fetch_begin(&sync);
    unsigned long flags = u64_stats_update_begin_irqsave(&sync);
    if (!arch_irqs_disabled() || preempt_count() != count + PREEMPT_DISABLE_OFFSET)
        return 6;
    u64_stats_inc(&stat);
    __k3_u54 zero = u64_stats_read(&stat);
    __k3_s54 positive = { 1, 1 };
    u64_stats_sub(&stat, positive);
    __k3_u54 borrowed = u64_stats_read(&stat);
    __k3_s54 negative = { -1, -1 };
    u64_stats_sub(&stat, negative);
    u64_stats_add(&stat, 42);
    u64_stats_update_end_irqrestore(&sync, flags);
    if (!arch_irqs_disabled() || preempt_count() != count)
        return 7;
    arch_local_irq_restore(prior);
    if (!u64_stats_fetch_retry(&sync, seq) || zero.low || zero.high ||
        borrowed.low != max.low || borrowed.high != max.high - 1)
        return 8;
    seq = u64_stats_fetch_begin(&sync);
    __k3_u54 value = u64_stats_read(&stat);
    if (value.low != 42 || value.high || u64_stats_fetch_retry(&sync, seq))
        return 9;
    return 0;
}
