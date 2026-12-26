// SPDX-License-Identifier: GPL-2.0
#include <linux/device.h>
#include <linux/fwnode.h>
#include <linux/klist.h>
#include <asm/k3_task_flags.h>

/* upstream device and klist helpers */

static struct device_link link;

int main(void)
{
    struct klist_node node;
    unsigned long ptrs[] = { 1, 2, 3, LONG_MAX, LONG_MAX + 1UL, ULONG_MAX };
    unsigned long flags;

    for (int i = 0; i < ARRAY_SIZE(ptrs); i++) {
        struct klist *owner = (struct klist *)ptrs[i];

        knode_set_klist(&node, owner);
        if (knode_dead(&node) || !klist_node_attached(&node) ||
            knode_klist(&node) != owner)
            return 1;
        node.n_dead = true;
        if (!knode_dead(&node) || !klist_node_attached(&node) ||
            knode_klist(&node) != owner)
            return 2;
        knode_set_klist(&node, NULL);
        if (knode_dead(&node) || klist_node_attached(&node))
            return 3;
    }
    for (int mask = 0; mask < 8; mask++) {
        flags = DL_FLAG_SYNC_STATE_ONLY;
        if (mask % 2)
            flags |= DL_FLAG_INFERRED;
        if (mask / 2 % 2)
            flags |= DL_FLAG_CYCLE;
        if (mask / 4)
            flags |= DL_FLAG_MANAGED;
        link.flags = flags;
        if (!device_link_flag_is_sync_state_only(link.flags) ||
            device_link_flag_is_sync_state_only(link.flags | DL_FLAG_PM_RUNTIME) ||
            device_link_test(&link, DL_FLAG_INFERRED) != mask % 2)
            return 4;
    }
    flags = fw_devlink_get_flags(FWLINK_FLAG_CYCLE);
    if (!device_link_flag_is_sync_state_only(flags) || !(flags & DL_FLAG_CYCLE) ||
        fw_devlink_get_flags(0) != FW_DEVLINK_FLAGS_RPM ||
        device_link_flag_is_sync_state_only(FW_DEVLINK_FLAGS_ON))
        return 5;
    return 42;
}
