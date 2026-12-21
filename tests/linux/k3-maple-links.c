// SPDX-License-Identifier: GPL-2.0-only
#include <linux/maple_tree.h>
#include <linux/xarray.h>
#include <linux/slab.h>

/* upstream maple links */

static unsigned long storage[3 * K3_MT_ALIGN];

int main(void)
{
	unsigned long address = (unsigned long)storage;
	struct maple_node *node = (void *)(address + (81 - address % 81) % 81);
	struct maple_node *last = (void *)(ULONG_MAX - 80UL);
	struct ma_state state = { 0 };
	struct maple_enode *child = mt_mk_node(node, maple_leaf_64);
	unsigned int type, slot;

	if (sizeof(*node) > 81 || xa_err(MA_ERROR(-12)) != -12)
		return 1;
	for (type = maple_dense; type <= maple_arange_64; type++) {
		struct maple_enode *link = mt_mk_node(last, type);
		struct maple_enode *root = mte_mk_root(link);
		if (mte_to_node(link) != last || mte_node_type(link) != type ||
		    !mte_has_null(link) || !xa_is_node(root) || xa_is_err(root) ||
		    mte_safe_root(root) != link || mte_node_type(root) != type)
			return 2;
		if (mte_has_null(mte_set_full(root)) ||
		    mte_clear_full(mte_set_full(root)) != root ||
		    mte_to_node(mte_set_full(root)) != last)
			return 3;
		if (type < maple_range_64)
			continue;
		for (slot = 0; slot < (type == maple_range_64 ? MAPLE_RANGE64_SLOTS :
				     MAPLE_ARANGE64_SLOTS); slot++) {
			mas_set_parent(&state, child, link, slot);
			if (mte_parent_slot(child) != slot || mte_parent(child) != last ||
			    ma_is_root(node) || ma_dead_node(node))
				return 4;
		}
	}
	node->parent = ma_parent_ptr(mas_tree_parent((&state)));
	if (!ma_is_root(node) || ma_dead_node(node) || mte_parent_slot(child))
		return 5;
	mte_set_node_dead(child);
	if (ma_is_root(node) || !ma_dead_node(node))
		return 6;
	return 42;
}
