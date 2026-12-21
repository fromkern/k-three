// SPDX-License-Identifier: GPL-2.0-only
#include <linux/sched.h>
#include <linux/nsfs.h>
#include <uapi/linux/nsfs.h>
#include <linux/ns_common.h>
#include <linux/exportfs.h>
#include <linux/pid.h>
#include <uapi/linux/pidfd.h>
#include <asm/k3_open.h>

/* upstream VFS ID operations */

static struct inode inode;
static struct ns_common ns;
static struct pid pid;
static struct nsfs_file_handle handle;
static unsigned int cells[5];

int main(void)
{
	int len = 0;
	pidfs_id_t last = { ULONG_MAX, 21 }, next;

	BUILD_BUG_ON(sizeof(handle) != sizeof(u32));
	BUILD_BUG_ON(sizeof(handle) != NSFS_FILE_HANDLE_SIZE_VER0);
	BUILD_BUG_ON(sizeof(struct mnt_ns_info) != MNT_NS_INFO_SIZE_VER0);
	BUILD_BUG_ON(sizeof(struct pidfd_info) != PIDFD_INFO_SIZE_VER1);
	BUILD_BUG_ON(offsetof(struct pidfd_info, coredump_mask) != PIDFD_INFO_SIZE_VER0);
	ns.ns_id = last;
	ns.ns_type = CLONE_NEWNS;
	inode.i_ino = ULONG_MAX;
	inode.i_private = &ns;
	if (nsfs_encode_fh(&inode, (u32 *)&handle, &len, NULL) != FILEID_INVALID || len != 1)
		return 1;
	if (nsfs_encode_fh(&inode, (u32 *)&handle, &len, NULL) != FILEID_NSFS ||
	    handle.ns_id.low != ULONG_MAX || handle.ns_id.high != 21 ||
	    handle.ns_type != CLONE_NEWNS || handle.ns_inum != ULONG_MAX)
		return 2;
	next = pidfs_next(last);
	if (pidfs_ino(next) != 2 || pidfs_gen(next) != 22 ||
	    pidfs_id_cmp(last, next) != -1 || pidfs_id_cmp(next, last) != 1 ||
	    pidfs_id_cmp(last, last))
		return 3;
	pid.ino = next;
	inode.i_private = &pid;
	len = 0;
	cells[2] = cells[3] = cells[4] = 17;
	if (pidfs_encode_fh(&inode, (u32 *)cells, &len, NULL) != FILEID_INVALID || len != 1)
		return 4;
	if (pidfs_encode_fh(&inode, (u32 *)cells, &len, NULL) != FILEID_KERNFS ||
	    cells[0] != 2 || cells[1] != 22 || cells[2] || cells[3] || cells[4] != 17)
		return 5;
	if (pidfs_export_permission(NULL, O_RDWR + O_LARGEFILE + O_CLOEXEC + PIDFD_THREAD + PIDFD_NONBLOCK) ||
	    pidfs_export_permission(NULL, O_RDWR + O_TRUNC) != -EINVAL)
		return 6;
	return 42;
}
