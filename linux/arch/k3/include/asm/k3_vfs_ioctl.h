/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_VFS_IOCTL_H
#define K3_VFS_IOCTL_H

#include <asm/k3_libfs.h>
#include <asm/k3_statx.h>
#include <linux/fiemap.h>

/* The fiemap and clone UAPI structures contain explicit octets. File
 * positions, lengths and differences inside the VFS use signed T54. */
static inline bool k3_ioctl_position(u64 field, loff_t *position)
{
	__k3_u54 magnitude;

	if (!k3_fs_unpack(field, &magnitude))
		return false;
	k3_s54_from_magnitude(&magnitude, 0, position);
	return true;
}

static inline int k3_fiemap_range(loff_t limit, u64 start, u64 *len)
{
	loff_t first, count, available;

	if (!k3_ioctl_position(start, &first) ||
	    !k3_ioctl_position(*len, &count) || (!count.low && !count.high))
		return -EINVAL;
	if (k3_s54_compare(&first, &limit) >= 0)
		return -EFBIG;
	if (!k3_s54_combine(&limit, &first, true, 0, &available))
		return -EOVERFLOW;
	if (k3_s54_compare(&count, &available) > 0) {
		__k3_u54 magnitude;

		k3_s54_magnitude(&available, &magnitude);
		if (!k3_statx_u64(len, magnitude))
			return -EOVERFLOW;
	}
	return 0;
}

static inline unsigned int k3_fiemap_rejected(unsigned int requested,
					      unsigned int supported)
{
	/* SYNC is always implemented. Only XATTR is otherwise compatible. */
	requested = k3_abi_drop(requested, FIEMAP_FLAG_SYNC);
	if (k3_abi_has(supported, FIEMAP_FLAG_XATTR))
		requested = k3_abi_drop(requested, FIEMAP_FLAG_XATTR);
	return requested;
}

static inline unsigned int k3_extent_flags(unsigned int flags)
{
	if (k3_abi_has(flags, FIEMAP_EXTENT_DELALLOC))
		flags = k3_abi_enable(flags, FIEMAP_EXTENT_UNKNOWN);
	if (k3_abi_has(flags, FIEMAP_EXTENT_DATA_ENCRYPTED))
		flags = k3_abi_enable(flags, FIEMAP_EXTENT_ENCODED);
	if (k3_abi_has(flags, FIEMAP_EXTENT_DATA_INLINE) ||
	    k3_abi_has(flags, FIEMAP_EXTENT_DATA_TAIL))
		flags = k3_abi_enable(flags, FIEMAP_EXTENT_NOT_ALIGNED);
	return flags;
}

static inline bool k3_ioctl_octets(const void *data, size_t n)
{
	const unsigned char *p = data;

	for (size_t i = 0; i < n; i++)
		if (p[i] > 255)
			return false;
	return true;
}
#endif
