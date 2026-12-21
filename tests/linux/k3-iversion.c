// SPDX-License-Identifier: GPL-2.0-only
#include <linux/sched.h>
#include <linux/iversion.h>

static struct inode node;
int main(void)
{
	__k3_u54 limit = { ULONG_MAX, 2541865828328UL };
	__k3_u54 zero = { 0, 0 };
	__k3_u54 raw = { ULONG_MAX, ULONG_MAX };
	__k3_u54 val = { 2541865828328UL, 0 };
	__k3_u54 seen;
	struct timespec64 ts = { { -1, 0 }, 999999999 };
	u64 attr;
	unsigned long sec, nsec;
	unsigned long flags = arch_local_irq_save();

	inode_set_iversion(&node, val);
	if (inode_iversion_need_inc(&node) || inode_maybe_inc_iversion(&node, false))
		return 1;
	seen = inode_query_iversion(&node);
	if (!inode_iversion_need_inc(&node) || seen.low != val.low || seen.high)
		return 2;
	seen = inode_query_iversion(&node);
	if (!inode_eq_iversion(&node, seen) || !inode_maybe_inc_iversion(&node, false))
		return 3;
	seen = inode_peek_iversion_raw(&node);
	if (seen.low || seen.high != 1 || inode_iversion_need_inc(&node))
		return 4;
	inode_set_iversion_queried(&node, limit);
	if (!inode_eq_iversion(&node, limit) || !inode_maybe_inc_iversion(&node, false) ||
	    !inode_eq_iversion_raw(&node, zero))
		return 5;
	inode_inc_iversion(&node);
	seen = inode_peek_iversion(&node);
	if (seen.low != 1 || seen.high != 0)
		return 6;
	inode_set_max_iversion_raw(&node, raw);
	inode_set_max_iversion_raw(&node, val);
	if (!inode_eq_iversion_raw(&node, raw) || k3_version_swap(&node, &val, zero) ||
	    val.low != ULONG_MAX || val.high != ULONG_MAX)
		return 7;
	inode_inc_iversion_raw(&node);
	if (!inode_eq_iversion_raw(&node, zero) || !arch_irqs_disabled())
		return 8;
	arch_local_irq_restore(flags);
	attr = time_to_chattr(&ts);
	if (!k3_wire_get(attr.octets, 8, 32, 32, &sec) || sec != 4294967295UL ||
	    !k3_wire_get(attr.octets, 8, 0, 32, &nsec) || nsec != 999999999)
		return 9;
	return 42;
}
