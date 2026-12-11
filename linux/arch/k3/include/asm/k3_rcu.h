/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_RCU_IDENTITY_H
#define K3_NATIVE_RCU_IDENTITY_H
struct callback_head;
/* No address in the full namespace is intrinsically invalid. A distinct
 * callable identity marks an unqueued head; accidental invocation traps. */
void k3_rcu_head_unqueued(struct callback_head *head);
#endif
