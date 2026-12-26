// SPDX-License-Identifier: GPL-2.0
#include <linux/sched.h>
#include <linux/fs.h>
#include <linux/fileattr.h>
#include <asm/k3_fileattr.h>

/* real file_attr conversions */

static const unsigned int legacy[] = { 8, 16, 32, 64, 128, 0x02000000, 0x20000000 };
static const unsigned int xfs[] = { 32, 8, 16, 128, 64, 0x8000, 0x200 };
static struct file_kattr k;
static struct file_attr wire;

int main(void)
{
	for (int i = 0; i < 7; i++) {
		fileattr_fill_flags(&k, legacy[i]);
		if (!k.flags_valid || k.fsx_valid || k.fsx_xflags != xfs[i])
			return 1;
		fileattr_fill_xflags(&k, xfs[i]);
		if (!k.fsx_valid || k.flags_valid || k.flags != legacy[i])
			return 2;
	}
	fileattr_fill_xflags(&k, 0x800082fbUL);
	k.fsx_extsize = 65537;
	k.fsx_cowextsize = 0xffffffffUL;
	k.fsx_projid = 349;
	k.fsx_nextents = 12;
	if (fileattr_to_file_attr(&k, &wire) || k.flags != 0x220000f8)
		return 3;
	if (wire.fa_xflags.octets[0] != 0xfb || wire.fa_xflags.octets[1] != 0x82 ||
	    wire.fa_xflags.octets[3] != 128 || wire.fa_projid.octets[1] != 1 ||
	    wire.fa_nextents.octets[0] != 12 || wire.fa_cowextsize.octets[3] != 255)
		return 4;
	if (file_attr_to_fileattr(&wire, &k) || k.fsx_xflags != 0x82f9 ||
	    k.flags != 0x220000f8 || k.fsx_nextents || k.fsx_extsize != 65537 ||
	    k.fsx_projid != 349 || k.fsx_cowextsize != 0xffffffffUL)
		return 5;
	wire.fa_xflags.octets[0] = 4;
	if (file_attr_to_fileattr(&wire, &k) != -EINVAL)
		return 6;
	wire.fa_xflags.octets[0] = 0;
	wire.fa_xflags.octets[6] = 1;
	if (file_attr_to_fileattr(&wire, &k) != -EINVAL)
		return 7;
	wire.fa_xflags.octets[6] = 0;
	wire.fa_extsize.octets[1] = 256;
	if (file_attr_to_fileattr(&wire, &k) != -EINVAL)
		return 8;
	k.fsx_projid = 4294967296UL;
	if (fileattr_to_file_attr(&k, &wire) != -EOVERFLOW)
		return 9;
	if (k3_attr_merge(0x801, k3_exclusive_xflags(0x882b)) != 0x803 ||
	    k3_attr_merge(0x20, k3_exclusive_flags(0x220000fb)) != 0x23)
		return 10;
	if (!k3_attr_changed(0x20, 0x08, FS_APPEND_FL) ||
	    k3_attr_changed(0x10, 0x30, FS_IMMUTABLE_FL))
		return 11;
	return 42;
}
