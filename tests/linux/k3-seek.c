// SPDX-License-Identifier: GPL-2.0-only
#include <linux/fs.h>
#include <asm/k3_pagemap.h>

/* upstream functions */

static struct file file;
static struct file_operations ops;

int main(void)
{
	loff_t one = { 1, 0 }, negative = { -1, 0 }, end = { -LONG_MAX, 1 };
	loff_t offset;
	u64 cookie = { 0 };

	file.f_op = &ops;
	file.f_pos = (loff_t){ LONG_MAX, 0 };
	cookie.octets[7] = 55;
	offset = vfs_setpos_cookie(&file, file.f_pos, end, &cookie);
	if (offset.low != LONG_MAX || offset.high || cookie.octets[7] != 55)
		return -1;
	offset = k3_seek_relative(&file, one, end, &cookie);
	if (offset.low != -LONG_MAX || offset.high != 1 || cookie.octets[7])
		return -2;
	cookie.octets[0] = 8;
	offset = k3_seek_relative(&file, one, end, &cookie);
	if (offset.low != -EINVAL || offset.high || cookie.octets[0] != 8 ||
	    k3_s54_compare(&file.f_pos, &end))
		return -3;
	offset = vfs_setpos_cookie(&file, negative, end, &cookie);
	if (offset.low != -EINVAL || cookie.octets[0] != 8)
		return -4;
	ops.fop_flags = FOP_UNSIGNED_OFFSET;
	offset = vfs_setpos_cookie(&file, negative, end, &cookie);
	if (offset.low != -1 || offset.high || cookie.octets[0])
		return -5;
	file.f_pos = K3_OFFSET_MAX;
	offset = k3_seek_relative(&file, one, K3_OFFSET_MAX, NULL);
	if (offset.low != -EOVERFLOW || offset.high || file.f_pos.high != LONG_MAX ||
	    file.f_pos.low != LONG_MAX)
		return -6;
	offset = negative;
	if (must_set_pos(&file, &offset, SEEK_END, end) != 1 ||
	    offset.low != LONG_MAX || offset.high)
		return -7;
	if (must_set_pos(&file, &offset, SEEK_HOLE, end) != 1 ||
	    k3_s54_compare(&offset, &end))
		return -8;
	if (must_set_pos(&file, &offset, SEEK_DATA, end) != -ENXIO)
		return -9;
	offset = (loff_t){ 0 };
	if (must_set_pos(&file, &offset, SEEK_CUR, end) ||
	    k3_s54_compare(&offset, &file.f_pos))
		return -10;
	return 42;
}
