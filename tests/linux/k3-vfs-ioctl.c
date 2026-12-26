// SPDX-License-Identifier: GPL-2.0
#include <linux/sched.h>
#include <linux/fs.h>
#include <linux/pagemap.h>
#include <linux/uaccess.h>
#include <linux/fileattr.h>
#include <asm/k3_vfs_ioctl.h>
#include <k3/control.h>

/* actual VFS ioctl helpers */

static struct file filp;
static struct file_operations ops;
static struct file_kattr attr;

int main(void)
{
	u64 start = { 0 }, len = { 0 };
	loff_t limit = { 5, 1 };
	int *on = (int *)59049;

	if (sizeof(struct fiemap) != 32 || sizeof(struct fiemap_extent) != 56 ||
	    FS_IOC_FIEMAP != 0xc020660b)
		return 1;
	if (k3_fiemap_range(limit, start, &len) != -EINVAL)
		return 2;
	for (int i = 0; i < 8; i++)
		len.octets[i] = 255;
	if (!k3_statx_u64(&start, (__k3_u54){ 7625597484986UL, 0 }) ||
	    k3_fiemap_range(limit, start, &len) || len.octets[0] != 6)
		return 3;
	for (int i = 1; i < 8; i++)
		if (len.octets[i])
			return 4;
	if (!k3_statx_u64(&start, (__k3_u54){ 5, 1 }) ||
	    k3_fiemap_range(limit, start, &len) != -EFBIG)
		return 5;
	start.octets[3] = 256;
	if (k3_fiemap_range(limit, start, &len) != -EINVAL ||
	    k3_ioctl_octets(&start, sizeof(start)))
		return 6;
	if (k3_fiemap_rejected(7, 7) != 4 || k3_fiemap_rejected(3, 0) != 2 ||
	    k3_fiemap_rejected(1, 0) || k3_fiemap_rejected(0x80000002UL, 2) != 0x80000000UL)
		return 7;
	if (k3_extent_flags(0x285) != 0x38f || k3_extent_flags(0x700) != 0x700 ||
	    k3_extent_flags(0x400) != 0x500)
		return 8;
	attr.fsx_valid = true;
	attr.fsx_xflags = 0x82f8;
	if (fileattr_has_fsx(&attr))
		return 9;
	attr.fsx_xflags++;
	if (!fileattr_has_fsx(&attr))
		return 10;
	filp.f_op = &ops;
	if (vfs_ioctl(&filp, FICLONE, 0) != -ENOTTY ||
	    ioctl_fioasync(4, &filp, on) != -EFAULT)
		return 11;
	if (k3t_write(1, 1) || !k3t_command(4) ||
	    !k3t_map(0, 59049, 4782969, 3) || !k3t_map(1, 59049, 4782969, 11))
		return 12;
	k3_uaccess_set_asid(1);
	filp.f_flags = O_NONBLOCK + O_APPEND;
	*on = 0;
	if (ioctl_fioasync(4, &filp, on))
		return 13;
	*on = 1;
	if (ioctl_fioasync(4, &filp, on) != -ENOTTY)
		return 14;
	filp.f_flags += FASYNC;
	if (ioctl_fioasync(4, &filp, on))
		return 15;
	return 42;
}
