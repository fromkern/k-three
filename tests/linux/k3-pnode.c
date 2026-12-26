// SPDX-License-Identifier: GPL-2.0
#include <linux/mnt_namespace.h>
#include <linux/mount.h>
#include <linux/fs.h>
#include <linux/nsproxy.h>
#include "../../../fs/pnode.h"

static struct mount first, second;

int main(void)
{
    if (peers(&first, &second))
        return 1;
    first.mnt_group_id = second.mnt_group_id = 42;
    if (!peers(&first, &second))
        return 2;
    first.mnt_t_flags = T_UNBINDABLE | T_UMOUNT_CANDIDATE;
    SET_MNT_MARK(&first);
    set_mnt_shared(&first);
    if (!IS_MNT_SHARED(&first) || !IS_MNT_MARKED(&first) ||
        IS_MNT_UNBINDABLE(&first) || !(first.mnt_t_flags & T_UMOUNT_CANDIDATE))
        return 3;
    CLEAR_MNT_SHARED(&first);
    CLEAR_MNT_MARK(&first);
    if (first.mnt_t_flags != T_UMOUNT_CANDIDATE)
        return 4;
    k3_mnt_clear_tflags(&first, T_MARKED | T_UMOUNT_CANDIDATE);
    if (first.mnt_t_flags)
        return 5;
    if ((CL_MAKE_SHARED | CL_SLAVE) & (CL_PRIVATE | CL_COPY_UNBINDABLE |
                                      CL_EXPIRE | CL_COPY_MNT_NS_FILE))
        return 6;
    return 42;
}
