// SPDX-License-Identifier: GPL-2.0-only
#include <linux/radix-tree.h>
#include <linux/sched.h>

/* upstream radix links */

static unsigned long arena[RADIX_TREE_MAX_PATH * (sizeof(struct radix_tree_node) + K3_XA_ALIGN)];
static struct radix_tree_root tree;

int main(void)
{
	struct radix_tree_node *parent = NULL;
	struct radix_tree_node *leaf;
	void **slot;
	unsigned long cursor = (unsigned long)arena;
	unsigned long span = 1;
	unsigned long address = ULONG_MAX - 8;
	void *value = (void *)address;
	int level;

	if (RADIX_TREE_MAX_PATH != 9 || entry_to_node(value) != value || entry_to_node(node_to_entry(value)) != value ||
	    !radix_tree_deref_retry(RADIX_TREE_RETRY) || radix_tree_exception(value))
		return 1;
	tree.xa_flags = ROOT_IS_IDR | __GFP_ZERO;
	root_tag_set(&tree, 0);
	root_tag_set(&tree, 2);
	root_tag_clear(&tree, 0);
	if (root_tags_get(&tree) != 9 || !is_idr(&tree))
		return 2;
	root_tag_clear_all(&tree);
	if (root_gfp_mask(&tree) != __GFP_ZERO || !is_idr(&tree))
		return 3;
	for (level = 0; level < RADIX_TREE_MAX_PATH; level++) {
		struct radix_tree_node *node;
		cursor += (9 - cursor % 9) % 9;
		node = (void *)cursor;
		cursor += sizeof(*node);
		/* Freshly allocated children and published entries converge on
		 * the same node before looking up IDR_FREE tags. */
		if (entry_to_node(node) != node ||
		    entry_to_node(node_to_entry(node)) != node ||
		    entry_to_node(entry_to_node(node_to_entry(node))) != node)
			return 7;
		node->shift = level * 3;
		node->slots[26] = parent ? node_to_entry(parent) : value;
		if (!parent)
			leaf = node;
		parent = node;
		span *= 27UL;
		if (node_maxindex(node) != span - 1 ||
		    next_index(ULONG_MAX, node, 27) != 0 ||
		    next_index(ULONG_MAX, node, 0) != ULONG_MAX - (span - 1))
			return 4;
	}
	tree.xa_head = node_to_entry(parent);
	if (__radix_tree_lookup(&tree, ULONG_MAX, &parent, &slot) != value ||
	    parent != leaf || slot != &leaf->slots[26])
		return 5;
	if (__radix_tree_lookup(&tree, ULONG_MAX - 1, NULL, NULL) ||
	    __radix_tree_lookup(&tree, 0, NULL, NULL))
		return 6;
	return 42;
}
