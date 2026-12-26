// SPDX-License-Identifier: GPL-2.0
#include <linux/bitmap.h>
#include <linux/slab.h>
#include <linux/xarray.h>
#include <asm/k3_task_flags.h>

/* upstream xarray walk */

static struct xarray tree;
static unsigned long storage[12][sizeof(struct xa_node) + K3_XA_ALIGN];

static struct xa_node *make_node(int n, int shift, struct xa_node *parent, int slot)
{
    unsigned long ptr = (unsigned long)storage[n];
    struct xa_node *node = (void *)(ptr + (K3_XA_ALIGN - ptr % K3_XA_ALIGN) % K3_XA_ALIGN);

    node->array = &tree;
    node->parent = parent;
    node->offset = slot;
    node->shift = shift;
    if (parent) {
        parent->slots[slot] = xa_mk_node(node);
        parent->count++;
    } else {
        tree.xa_head = xa_mk_node(node);
    }
    return node;
}

int main(void)
{
    XA_STATE(cursor, &tree, 26);
    struct xa_node *root = make_node(0, 3, NULL, 0);
    struct xa_node *left = make_node(1, 0, root, 0);
    struct xa_node *right = make_node(2, 0, root, 1);
    void *a = xa_mk_value(17), *b = xa_mk_value(19);

    if (xa_limit_32b.max != 4294967295UL || xa_limit_31b.max != 2147483647UL ||
        xa_limit_16b.max != 65535 || max_index(tree.xa_head) != 728)
        return 1;
    tree.xa_flags = XA_FLAGS_LOCK_IRQ;
    if (xa_lock_type(&tree) != XA_LOCK_IRQ)
        return 2;
    tree.xa_flags = XA_FLAGS_LOCK_BH;
    if (xa_lock_type(&tree) != XA_LOCK_BH)
        return 3;
    left->slots[26] = a;
    right->slots[0] = b;
    left->count = left->nr_values = right->count = right->nr_values = 1;

    /* Page-cache insertion reuses this cursor after an empty search.
     * A balanced AND with zero used to advance slot 2 to slot 3 and
     * expose neighboring entries as conflicts at the end of the leaf. */
    for (unsigned int i = 0; i < XA_CHUNK_SIZE; ++i) {
        xas_set(&cursor, i);
        if (xas_find_conflict(&cursor) != left->slots[i] ||
            cursor.xa_node != left || cursor.xa_offset != i || cursor.xa_index != i)
            return 14;
    }
    if (xas_find_conflict(&cursor) || cursor.xa_offset != 26)
        return 15;
    /* The same slot belongs to the nine-slot range but lies beyond the
     * three-slot range. Exhaustion restores the first slot of each. */
    XA_STATE_ORDER(three, &tree, 18UL, 1);
    XA_STATE_ORDER(nine, &tree, 18UL, 2);
    if (xas_find_conflict(&three) || three.xa_offset != 18 ||
        xas_find_conflict(&nine) != a || nine.xa_offset != 26 ||
        xas_find_conflict(&nine) || nine.xa_offset != 18)
        return 16;
    xas_set(&cursor, 26);
    if (xas_load(&cursor) != a || cursor.xa_offset != 26)
        return 4;
    if (__xas_next(&cursor) != b || cursor.xa_index != 27 || cursor.xa_offset != 0)
        return 5;
    xas_set_mark(&cursor, XA_MARK_2);
    if (!xa_marked(&tree, XA_MARK_2) || !xas_get_mark(&cursor, XA_MARK_2) ||
        !node_get_mark(root, 1, XA_MARK_2))
        return 6;
    if (__xas_prev(&cursor) != a || cursor.xa_index != 26 || cursor.xa_offset != 26)
        return 7;
    if (xas_find(&cursor, 27) != b || cursor.xa_index != 27)
        return 8;
    xas_set(&cursor, 9);
    if (xas_find_marked(&cursor, 27, XA_MARK_2) != b || cursor.xa_index != 27)
        return 9;
    xas_clear_mark(&cursor, XA_MARK_2);
    if (xa_marked(&tree, XA_MARK_2) || node_any_mark(root, XA_MARK_2) ||
        node_get_mark(right, 0, XA_MARK_2) || xa_lock_type(&tree) != XA_LOCK_BH)
        return 10;
    root = make_node(3, 24, NULL, 0);
    for (int i = 1; i < 9; ++i)
        root = make_node(3 + i, 24 - 3 * i, root, 26);
    root->slots[26] = a;
    root->count = root->nr_values = 1;
    xas_set(&cursor, ULONG_MAX);
    if (max_index(tree.xa_head) != ULONG_MAX || xas_load(&cursor) != a ||
        cursor.xa_offset != 26 || cursor.xa_node != root)
        return 11;
    xas_set_mark(&cursor, XA_MARK_1);
    xas_set(&cursor, 0);
    if (xas_find_marked(&cursor, ULONG_MAX, XA_MARK_1) != a ||
        cursor.xa_index != ULONG_MAX)
        return 12;
    xas_pause(&cursor);
    if (cursor.xa_index || cursor.xa_node != XAS_BOUNDS)
        return 13;
    return 42;
}
