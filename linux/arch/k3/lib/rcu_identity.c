/* SPDX-License-Identifier: GPL-2.0-only */
#include <asm/k3_rcu.h>
void k3_rcu_head_unqueued(struct callback_head *head)
{
    (void)head;
    __builtin_trap();
}
