// SPDX-License-Identifier: GPL-2.0-only
#include <linux/mnt_namespace.h>
#include <linux/mount.h>
#include <linux/fs.h>
#include <linux/nsproxy.h>
#include <asm/k3_libfs.h>
#include <asm/k3_super.h>
#include <asm/k3_open.h>
#include "../../../fs/mount.h"

/* upstream mount option and timestamp helpers */

int main(void)
{
	struct mount_attr wire = {};
	struct k3_mount_options options;
	unsigned long flags = MS_NOSUID + MS_NODEV + MS_NOEXEC + MS_RDONLY + MS_NOSYMFOLLOW;
	unsigned int mask = MNT_NOSUID | MNT_NODEV | MNT_NOEXEC | MNT_READONLY | MNT_NOSYMFOLLOW;
	time64_t now = { LONG_MAX, 0 }, limit = { LONG_MIN + TIME_UPTIME_SEC_MAX - 1, 1 };
	time64_t top = K3_TIME_MAX_INIT;
	__k3_u54 stamp;

	if (k3_path_mount_flags(flags, 0) != (mask | MNT_RELATIME) ||
	    k3_path_mount_flags(flags + MS_REMOUNT, MNT_NOATIME | MNT_NODIRATIME) !=
		(mask | MNT_NOATIME | MNT_NODIRATIME) ||
	    k3_path_mount_flags(flags + MS_STRICTATIME + MS_NOATIME, 0) != mask)
		return 1;
	if (flags_to_propagation_type(MS_SHARED + MS_REC + MS_SILENT) != MS_SHARED ||
	    flags_to_propagation_type(MS_SHARED + MS_SLAVE) ||
	    flags_to_propagation_type(MS_PRIVATE + MS_BIND))
		return 2;
	if (!k3_mount_at_valid(AT_EMPTY_PATH + AT_RECURSIVE + OPEN_TREE_CLOEXEC, true) ||
	    k3_mount_at_valid(OPEN_TREE_CLONE, false) ||
	    k3_mount_at_valid(AT_RECURSIVE + 2, true))
		return 3;
	wire.attr_set = k3_open_put(MOUNT_ATTR_RDONLY + MOUNT_ATTR_NOSYMFOLLOW + MOUNT_ATTR_NOATIME);
	wire.attr_clr = k3_open_put(MOUNT_ATTR__ATIME);
	wire.propagation = k3_open_put(MS_SLAVE);
	if (k3_decode_mount_attr(&wire, &options) || options.propagation != MS_SLAVE ||
	    options.attr_clr != MOUNT_ATTR__ATIME ||
	    k3_mount_atime(options.attr_set) != MOUNT_ATTR_NOATIME ||
	    attr_flags_to_mnt_flags(options.attr_set) != (MNT_READONLY | MNT_NOSYMFOLLOW))
		return 4;
	if (k3_mount_attr_valid(MOUNT_ATTR_IDMAP, false) ||
	    !k3_mount_attr_valid(MOUNT_ATTR_IDMAP, true))
		return 5;
	wire.propagation = k3_open_put(MS_SHARED + MS_PRIVATE);
	if (k3_decode_mount_attr(&wire, &options) != -EINVAL)
		return 6;
	wire.propagation = k3_open_put(0);
	wire.attr_set.octets[7] = 1;
	if (k3_decode_mount_attr(&wire, &options) != -EINVAL)
		return 7;
	wire.attr_set.octets[7] = 0;
	wire.userns_fd.octets[7] = 256;
	if (k3_decode_mount_attr(&wire, &options) != -EINVAL)
		return 8;
	if (k3_mnt_time_expires(now, &limit) || !k3_mnt_time_expires(top, &top))
		return 9;
	limit.low--;
	if (!k3_mnt_time_expires(now, &limit))
		return 10;
	event.low = ULONG_MAX;
	stamp = k3_mnt_event();
	if (stamp.low || stamp.high != 1 || k3_mnt_cmp(stamp, event))
		return 11;
	event.low = event.high = ULONG_MAX;
	stamp = k3_mnt_event();
	if (stamp.low || stamp.high)
		return 12;
	return 42;
}
