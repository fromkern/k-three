// SPDX-License-Identifier: GPL-2.0-only
#include <linux/sched.h>
#include <asm/k3_super.h>
#include <asm/k3_task_flags.h>

int main(void)
{
	unsigned long internal = SB_DEAD + SB_DYING + SB_FORCE + SB_NOSEC +
				 SB_BORN + SB_ACTIVE + SB_NOUSER;
	unsigned long selected = k3_mount_sb_flags(4294967295UL);

	if (hweight_long(internal) != 7 || hweight_long(selected) != 8 ||
	    (selected & internal))
		return -1;
	if (k3_mount_sb_flags(32 + 256 + 4096 + 8192) ||
	    k3_mount_sb_flags(32769) != SB_RDONLY + SB_SILENT)
		return -2;
	if (k3_mount_sb_flags(8388608 + 33554432) != SB_I_VERSION + SB_LAZYTIME)
		return -3;
	if (k3_flags_word_clear(selected | internal, K3_SB_REMOUNT) !=
	    internal + SB_DIRSYNC + SB_SILENT + SB_POSIXACL)
		return -4;
	return 42;
}
