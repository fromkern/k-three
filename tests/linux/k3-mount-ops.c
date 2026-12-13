/* SPDX-License-Identifier: EUPL-1.2 */
#include <asm/k3_mount.h>

int k3_mount_ops(void);
int k3_mount_ops(void)
{
    int flags = K3_ROOT_MOUNT_DEFAULT;
    if (flags != 32769 || !k3_root_readonly(flags)) return 1;
    if (k3_root_mount_setup(&flags, "x", false) || flags != 32769) return 2;
    if (!k3_root_mount_setup(&flags, "", false) ||
        !k3_root_mount_setup(&flags, "", false) ||
        flags != 32768 || k3_root_readonly(flags)) return 3;
    if (!k3_root_mount_setup(&flags, "", true) ||
        !k3_root_mount_setup(&flags, "", true) ||
        flags != 32769 || !k3_root_readonly(flags)) return 4;
    if (k3_root_mount_mode(4294967294UL, true) != 4294967295UL) return 5;
    if (k3_root_mount_mode(4294967295UL, false) != 4294967294UL) return 6;
    if (k3_root_wait_ms(3812798742) != 3812798742000UL) return 7;
    if (k3_root_wait_ms(3812798743) != -1 || k3_root_wait_ms(-1) != -1) return 8;
    return k3_root_wait_ms(0) != 0;
}
