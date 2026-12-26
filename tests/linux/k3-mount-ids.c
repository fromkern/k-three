// SPDX-License-Identifier: GPL-2.0
#include <linux/mnt_namespace.h>
#include <linux/mount.h>
#include <linux/fs.h>
#include <linux/nsproxy.h>
#include <asm/k3_libfs.h>
#include <asm/k3_super.h>
#include "../../../fs/mount.h"

int main(void)
{
	__k3_u54 id = { ULONG_MAX, 0 }, next, roundtrip;
	__k3_u54 top = { 4349664324330UL, 2419055UL };
	__u64 wire;

	if (MS_SHARED != 1048576U || MS_PRIVATE != 262144U ||
	    MS_NOUSER != 2147483648U || MS_RMT_MASK != 41943121U ||
	    k3_mount_sb_flags(MS_RMT_MASK) != K3_SB_REMOUNT)
		return 1;
	if (!k3_mnt_next(id, &next) || next.low || next.high != 1 ||
	    k3_mnt_cmp(next, id) <= 0 || k3_mnt_cmp(id, next) >= 0)
		return 2;
	if (!k3_mnt_pack(next, &wire) || !k3_fs_unpack(wire, &roundtrip) ||
	    k3_mnt_cmp(roundtrip, next))
		return 3;
	id = top;
	id.low--;
	if (!k3_mnt_next(id, &next) || k3_mnt_cmp(top, next) ||
	    !k3_mnt_pack(next, &wire))
		return 4;
	for (unsigned int i = 0; i < 8; ++i)
		if (wire.octets[i] != 255)
			return 5;
	if (k3_mnt_next(top, &id) || id.low != top.low - 1 || id.high != top.high)
		return 6;
	next.low++;
	if (k3_mnt_pack(next, &wire))
		return 7;
	return 42;
}
