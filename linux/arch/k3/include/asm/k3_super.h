/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_SUPER_H
#define K3_SUPER_H

#include <linux/fs.h>
#include <uapi/linux/mount.h>

/* Only path_mount's eight public selectors may cross into s_flags.
 * The high UAPI selectors have binary place values, independent of
 * the native C shift operator. Never pass through the private flags. */
static inline unsigned int k3_mount_sb_flags(unsigned long flags)
{
    unsigned int sb = 0;

    if (flags % 2) sb += SB_RDONLY;
    if (flags / MS_SYNCHRONOUS % 2) sb += SB_SYNCHRONOUS;
    if (flags / MS_MANDLOCK % 2) sb += SB_MANDLOCK;
    if (flags / MS_DIRSYNC % 2) sb += SB_DIRSYNC;
    if (flags / MS_SILENT % 2) sb += SB_SILENT;
    if (flags / 65536UL % 2) sb += SB_POSIXACL;
    if (flags / 8388608UL % 2) sb += SB_I_VERSION;
    if (flags / 33554432UL % 2) sb += SB_LAZYTIME;
    return sb;
}
#endif
