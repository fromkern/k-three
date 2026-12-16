/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/string.h>
#include <linux/sched/task.h>
#include <asm/k3_clone_args.h>
#include <linux/nstree.h>
#include <linux/rbtree_augmented.h>

static struct ns_common nodes[9];

static int check_namespace_tree(void)
{
    struct rb_node probe;
    struct rb_node *high = (struct rb_node *)ULONG_MAX;
    rb_set_parent_color(&probe, high, RB_BLACK);
    if (rb_parent(&probe) != high || !rb_is_black(&probe)) return 10;
    rb_set_parent(&probe, (struct rb_node *)1UL);
    if (rb_parent(&probe) != (struct rb_node *)1UL || !rb_is_black(&probe)) return 11;

    __k3_u54 last = { ULONG_MAX, 1 };
    __k3_u54 next = k3_next_namespace_id(&last);
    if (next.high != 2 || next.low) return 12;

    /* Ordered insertions force rotations. Erase internal and leaf nodes,
     * checking the ordered RCU list as well as the tree. */
    for (int i = 0; i < 9; ++i) {
        struct ns_common *n = &nodes[i];
        n->ns_type = CLONE_NEWNS;
        RB_CLEAR_NODE(&n->ns_tree_node);
        INIT_LIST_HEAD(&n->ns_list_node);
        __ns_tree_add(n, &mnt_ns_tree);
        if (i && k3_namespace_order(nodes[i-1].ns_id, n->ns_id) >= 0) return 13;
    }
    int err = 0;
    rcu_read_lock();
    for (int i = 0; i < 9; ++i) {
        struct ns_common *n = &nodes[i];
        if (ns_tree_lookup_rcu(n->ns_id, CLONE_NEWNS) != n) err = 14;
        if (i && __ns_tree_adjoined_rcu(n, &mnt_ns_tree, true) != &nodes[i-1]) err = 15;
    }
    rcu_read_unlock();
    for (int i = 0; i < 9; ++i) {
        struct ns_common *n = &nodes[(i * 5 + 3) % 9];
        __ns_tree_remove(n, &mnt_ns_tree);
        rcu_read_lock();
        if (ns_tree_lookup_rcu(n->ns_id, CLONE_NEWNS) || !RB_EMPTY_NODE(&n->ns_tree_node))
            err = 16;
        rcu_read_unlock();
    }
    return err;
}

int k3_clone_ops(void);
int k3_clone_ops(void)
{
    struct kernel_clone_args args = { .stack = 7625597484986UL };
    for (int i = 0; i < 16; i++) {
        args.kthread = i % 2;
        args.io_thread = (i / 2) % 2;
        args.user_worker = (i / 4) % 2;
        args.no_files = i / 8;
        if (args.kthread + 2 * args.io_thread + 4 * args.user_worker +
                8 * args.no_files != i || args.stack != 7625597484986UL)
            return 1;
    }
    unsigned long decoded = 0;
    __u64 wire = k3_clone_encode(ULONG_MAX);
    if (!k3_clone_decode(&wire, &decoded) || decoded != ULONG_MAX)
        return 2;
    if (!k3_wire_put(wire.octets, 8, 63, 1, 1) ||
        k3_clone_decode(&wire, &decoded) || decoded != ULONG_MAX ||
        k3_clone3_valid(&wire, 0))
        return 3;
    wire = k3_thread_flags(CLONE_FS + CLONE_FILES + CLONE_VM + SIGCHLD);
    if (!k3_clone_decode(&wire, &decoded) ||
        decoded != CLONE_FS + CLONE_FILES + CLONE_VM + CLONE_UNTRACED)
        return 4;
    wire = k3_clone_encode(CLONE_NEWTIME + 4294967296UL);
    if (!k3_clone3_valid(&wire, SIGCHLD) ||
        !k3_clone_requested(&wire, K3_CLONE_CLEAR_SIGHAND))
        return 5;
    if (!k3_wire_put(wire.octets, 8, K3_CLONE_SIGHAND, 1, 1) ||
        k3_clone3_valid(&wire, 0))
        return 6;
    wire = k3_clone_encode(CLONE_THREAD);
    if (k3_clone3_valid(&wire, SIGCHLD) || !k3_clone3_valid(&wire, 0))
        return 7;
    wire = k3_clone_encode(CLONE_DETACHED);
    if (k3_clone3_valid(&wire, 0))
        return 8;
    if (!k3_unshare_valid(CLONE_NEWNET + CLONE_NEWTIME + CLONE_FS + CLONE_SYSVSEM) ||
        k3_unshare_valid(CLONE_IO) || k3_unshare_valid(CLONE_PIDFD) ||
        k3_unshare_valid(CLONE_SETTLS) || k3_unshare_valid(SIGCHLD))
        return 9;
    wire = k3_clone_encode(CLONE_NEWUSER);
    if (k3_clone_new_nsproxy(&wire) || !k3_setns_valid(CLONE_NEWUSER)) return 17;
    wire = k3_clone_encode(CLONE_NEWNS + CLONE_NEWNET);
    if (!k3_clone_new_nsproxy(&wire) || !k3_setns_valid(CLONE_NEWNS + CLONE_NEWNET) ||
        k3_setns_valid(CLONE_NEWNS + CLONE_FS) || k3_setns_valid(0)) return 18;
    return check_namespace_tree();
}
