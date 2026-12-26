// SPDX-License-Identifier: GPL-2.0
#include <linux/sched.h>
#include <linux/fs.h>
#include <linux/pagemap.h>
#include <linux/statfs.h>
#include <linux/exportfs.h>
#include <asm/k3_libfs.h>

/* real libfs helpers */

static struct dentry entry;
static struct super_block super;
static struct kstatfs stat;
static struct inode child, parent;
static struct fid handle;
static __u8 uuid[16];

static int check_attr(u64 value, const char *fmt, const char *want, size_t cap)
{
	char text[24];
	int n = k3_attr_number(text, cap, fmt, value);

	if (n < 0 || n != strlen(want))
		return 0;
	for (int i = 0; i <= n; i++)
		if (text[i] != want[i])
			return 0;
	return 1;
}

int main(void)
{
	loff_t pos = { 1, 0 };
	char data[5] = { 0 };
	u64 number = { 0 };
	int n = 2;

	super.s_magic = 12345;
	super.s_dev = MKDEV(4095, 1048575);
	entry.d_sb = &super;
	if (simple_statfs(&entry, &stat) || stat.f_bsize != 729 ||
	    stat.f_namelen != NAME_MAX || stat.f_type != 12345 ||
	    stat.f_fsid.val[0] != 4294967295UL || stat.f_fsid.val[1])
		return 1;
	for (int i = 0; i < 16; i++)
		uuid[i].octets[0] = i;
	stat.f_fsid = uuid_to_fsid(uuid);
	if (stat.f_fsid.val[0] != 0x08080808 || stat.f_fsid.val[1] != 0x08080808)
		return 2;
	if (!k3_dir_seek(&pos, (loff_t){ LONG_MAX, 0 }, SEEK_CUR) ||
	    pos.high != 1 || pos.low != -LONG_MAX)
		return 3;
	pos = (loff_t){ 1, 0 };
	if (k3_dir_seek(&pos, (loff_t){ LONG_MAX, LONG_MAX }, SEEK_CUR))
		return 4;
	pos = (loff_t){ -1, 0 };
	if (k3_dir_seek(&pos, (loff_t){ 0, 0 }, SEEK_SET) ||
	    memory_read_from_buffer(data, 4, &pos, "abcd", 4) != -EINVAL)
		return 5;
	pos = (loff_t){ 1, 0 };
	if (memory_read_from_buffer(data, 4, &pos, "abcd", 4) != 3 ||
	    pos.low != 4 || pos.high || data[0] != 'b' || data[1] != 'c' || data[2] != 'd' || data[3])
		return 6;
	pos = (loff_t){ 1, 1 };
	if (memory_read_from_buffer(data, 1, &pos, "abcd", 4) || pos.high != 1 || pos.low != 1)
		return 7;
	child.i_ino = 4294967295UL;
	child.i_generation = 17;
	parent.i_ino = 260;
	parent.i_generation = 42;
	if (generic_encode_ino32_fh(&child, (__u32 *)&handle, &n, &parent) != FILEID_INVALID ||
	    n != 4 || generic_encode_ino32_fh(&child, (__u32 *)&handle, &n, &parent) != FILEID_INO32_GEN_PARENT ||
	    handle.i32.parent_ino.octets[0] != 4 || handle.i32.parent_ino.octets[1] != 1 ||
	    handle.i32.gen.octets[0] != 17 || handle.i32.parent_gen.octets[0] != 42)
		return 8;
	child.i_ino++;
	if (generic_encode_ino32_fh(&child, (__u32 *)&handle, &n, NULL) != FILEID_INVALID)
		return 9;
	if (generic_check_addressable(9, number))
		return 10;
	number.octets[5] = 1;
	if (generic_check_addressable(12, number) || generic_check_addressable(8, number) != -EINVAL ||
	    generic_check_addressable(13, number) != -EFBIG)
		return 11;
	for (int i = 0; i < 8; i++)
		number.octets[i] = 255;
	if (!check_attr(number, "%llu\n", "18446744073709551615\n", 24) ||
	    !check_attr(number, "%+04lld", "-001", 24) ||
	    !check_attr(number, "%#llX", "0XFFFF", 7))
		return 12;
	number = (u64){ 0 };
	number.octets[7] = 128;
	if (!check_attr(number, "%lld", "-9223372036854775808", 24))
		return 13;
	number.octets[1] = 256;
	if (generic_check_addressable(9, number) != -EINVAL ||
	    k3_attr_number(data, sizeof(data), "%llu", number) != -EINVAL)
		return 14;
	return 42;
}
