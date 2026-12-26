// SPDX-License-Identifier: GPL-2.0
#include <linux/sched.h>
#include <linux/fs.h>
#include <linux/dirent.h>
#include <linux/uaccess.h>
#include <linux/sched/signal.h>
#include <asm/k3_libfs.h>
#include <asm/k3_open.h>
#include <k3/control.h>

/* upstream directory emitters */

int main(void)
{
	struct linux_dirent *old = (void *)59049;
	struct linux_dirent64 *first = (void *)59149;
	struct getdents_callback narrow = { .ctx.count = 64, .current_dir = old };
	struct getdents_callback64 wide = { .ctx.count = 64, .current_dir = first };
	loff_t high = { -1, 1 };
	loff_t overflow = { 0, 1 };
	loff_t decoded;
	u64 ino = k3_dirent_ino(ULONG_MAX);
	const char name[] = { 302, 'z', 0 };

	if (filldir(&narrow.ctx, name, 2, high, ino, DT_DIR) || narrow.error != -EFAULT)
		return 1;
	if (k3t_write(1, 1) || !k3t_command(4) ||
	    !k3t_map(0, 59049, 4782969, 3) || !k3t_map(1, 59049, 4782969, 11))
		return 2;
	k3_uaccess_set_asid(1);
	if (!filldir(&narrow.ctx, name, 2, high, ino, DT_DIR) ||
	    old->d_ino != ULONG_MAX || old->d_off != ULONG_MAX ||
	    old->d_name[0] != 302 || old->d_name[1] != 'z' || old->d_name[2] ||
	    ((unsigned char *)old)[old->d_reclen - 1] != DT_DIR)
		return 3;
	if (filldir(&narrow.ctx, name, 2, overflow, ino, DT_REG) || narrow.error != -EOVERFLOW)
		return 4;
	if (!filldir64(&wide.ctx, name, 2, high, ino, DT_DIR) ||
	    first->d_type != DT_DIR || first->d_reclen != 24 || first->d_name[0] != 302 ||
	    first->d_name[2] || !k3_time_decode_le64(&first->d_off, &decoded) ||
	    decoded.low != -1 || decoded.high != 1)
		return 5;
	for (int i = 0; i < 8; i++)
		if (first->d_ino.octets[i] != ino.octets[i])
			return 6;
	if (!filldir64(&wide.ctx, "z", 1, overflow, ino, DT_REG + FILLDIR_FLAG_NOINTR) ||
	    !k3_time_decode_le64(&first->d_off, &decoded) || decoded.low || decoded.high != 1 ||
	    wide.ctx.count != 16)
		return 7;
	if (filldir64(&wide.ctx, "x", 1, high, ino, DT_REG) || wide.error != -EINVAL)
		return 8;
	wide.ctx.count = 64;
	if (filldir64(&wide.ctx, "/", 1, high, ino, DT_REG) || wide.error != -EIO)
		return 9;
	ino.octets[3] = 256;
	if (filldir64(&wide.ctx, name, 2, high, ino, DT_DIR + FILLDIR_FLAG_NOINTR) ||
	    wide.error != -EOVERFLOW || wide.ctx.count != 64)
		return 10;
	return 42;
}
