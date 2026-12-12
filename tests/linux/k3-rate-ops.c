/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/types.h>
#include <asm/string.h>
#include <linux/ratelimit.h>

int k3_rate_ops(void);
int k3_rate_ops(void)
{
    struct ratelimit_state rs;
    ratelimit_state_init(&rs, 5, 7);
    ratelimit_set_flags(&rs, RATELIMIT_MSG_ON_RELEASE | RATELIMIT_INITIALIZED);
    ratelimit_state_inc_miss(&rs);
    if (ratelimit_state_get_miss(&rs) != 1) return 1;
    unsigned long flags = arch_local_irq_save();
    ratelimit_state_reset_interval(&rs, 13);
    int disabled = arch_irqs_disabled();
    arch_local_irq_restore(flags);
    if (!disabled || rs.flags != RATELIMIT_MSG_ON_RELEASE) return 2;
    if (ratelimit_state_get_miss(&rs) || rs.interval != 13) return 3;
    return atomic_read(&rs.rs_n_left) != 7;
}
