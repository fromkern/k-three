/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_NATIVE_MOUNT_H
#define K3_NATIVE_MOUNT_H

#include <linux/types.h>
#include <vdso/limits.h>
#include <vdso/time64.h>
#include <uapi/linux/mount.h>

/* init_mount takes numeric Linux UAPI flags. MS_RDONLY is the low bit
 * of the external value. Preserve every other flag across ro/rw options
 * and the read-only retry, without applying trit operators to this value.
 */
_Static_assert(MS_RDONLY == 1 && MS_SILENT % 2 == 0);
#define K3_ROOT_MOUNT_DEFAULT (MS_RDONLY + MS_SILENT)

static inline bool k3_root_readonly(int flags)
{
    return flags % 2 != 0;
}

static inline int k3_root_mount_mode(int flags, bool ro)
{
    return flags - flags % 2 + (ro ? MS_RDONLY : 0);
}

static inline int k3_root_mount_setup(int *flags, const char *arg, bool ro)
{
    if (*arg)
        return 0;
    *flags = k3_root_mount_mode(*flags, ro);
    return 1;
}

/* Invalid or excessive timeouts select Linux's indefinite wait. */
static inline int k3_root_wait_ms(int sec)
{
    if (sec < 0 || sec > INT_MAX / MSEC_PER_SEC)
        return -1;
    return sec * MSEC_PER_SEC;
}

#endif
