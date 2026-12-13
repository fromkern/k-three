/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/dqblk_qtree.h>
#include <linux/kernfs.h>
#include <uapi/linux/stat.h>
#include <asm/k3_trap.h>

int k3_boundary_ops(void);
int k3_boundary_ops(void)
{
    struct qtree_mem_dqinfo tree = { 0 };
    tree.dqi_usable_bs = 1024;
    if (qtree_depth(&tree) != 4) return 1;
    tree.dqi_usable_bs = 1023;
    if (qtree_depth(&tree) != 5) return 2;
    tree.dqi_usable_bs = 8;
    if (qtree_depth(&tree) != 32) return 3;
    tree.dqi_usable_bs = 262144;
    if (qtree_depth(&tree) != 2) return 4;
    if (!S_ISDIR(0040755) || S_ISREG(0040755) || !S_ISREG(0100644)) return 5;
    if (!S_ISLNK(0120777) || !S_ISCHR(0020600) || !S_ISBLK(0060000)) return 6;
    if (!S_ISFIFO(0010600) || !S_ISSOCK(0140777)) return 7;
    if (k3_trap_to_signal(1) != SIGFPE || k3_trap_to_signal(2) != SIGSEGV ||
        k3_trap_to_signal(3) != SIGILL || k3_trap_to_signal(4) != SIGFPE ||
        k3_trap_to_signal(5) != SIGTRAP) return 8;
#ifdef CONFIG_KERNFS
    static struct kernfs_node node;
    node.id.low = 7625597484986UL;
    node.id.high = 3812798742494UL;
    node.flags = KERNFS_DIR | KERNFS_NS | KERNFS_REMOVING;
    if (kernfs_ino(&node) != node.id.low || kernfs_gen(&node) != node.id.high) return 9;
    if (kernfs_type(&node) != KERNFS_DIR || !kernfs_ns_enabled(&node)) return 10;
#endif
    return 0;
}
