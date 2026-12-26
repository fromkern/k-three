/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_FILEATTR_H
#define K3_FILEATTR_H

#include <linux/fileattr.h>

/* Linux reserves bit 2 and bits 17..30 in the published xflag layout. */
_Static_assert(FS_XFLAGS_MASK == 0x8001fffbU, "update K3 xflag projection");
_Static_assert(sizeof(struct file_attr) == 24 && sizeof(struct fsxattr) == 28,
	       "file attribute octet layouts");

static inline unsigned int k3_known_xflags(unsigned int xflags)
{
	return k3_abi_drop(xflags % 131072U, 4) +
	       (k3_abi_has(xflags, FS_XFLAG_HASATTR) ? FS_XFLAG_HASATTR : 0);
}

static inline unsigned int k3_writable_xflags(unsigned int xflags)
{
	return k3_abi_drop(k3_abi_drop(xflags, FS_XFLAG_PREALLOC), FS_XFLAG_HASATTR);
}

static inline bool k3_attr32_read(const __u32 *wire, unsigned int *field)
{
	unsigned long value;

	if (!k3_wire_get(wire->octets, 4, 0, 32, &value))
		return false;
	*field = value;
	return true;
}

static inline bool k3_attr32_write(__u32 *wire, unsigned int field)
{
	return k3_wire_put(wire->octets, 4, 0, 32, field);
}

static inline bool k3_attr_changed(unsigned int old, unsigned int next, unsigned int selector)
{
	return k3_abi_has(old, selector) != k3_abi_has(next, selector);
}

/* Preserve old filesystem-specific flags during either UAPI update.
 * A caller may already have enabled some of the same selectors. */
static inline unsigned int k3_attr_merge(unsigned int flags, unsigned int extra)
{
	for (unsigned int selector = 1; extra; selector *= 2) {
		if (extra % 2)
			flags = k3_abi_enable(flags, selector);
		extra /= 2;
	}
	return flags;
}

static inline unsigned int k3_exclusive_xflags(unsigned int old)
{
	old = k3_abi_drop(old, FS_XFLAG_SYNC);
	old = k3_abi_drop(old, FS_XFLAG_IMMUTABLE);
	old = k3_abi_drop(old, FS_XFLAG_APPEND);
	old = k3_abi_drop(old, FS_XFLAG_NODUMP);
	old = k3_abi_drop(old, FS_XFLAG_NOATIME);
	old = k3_abi_drop(old, FS_XFLAG_DAX);
	return k3_abi_drop(old, FS_XFLAG_PROJINHERIT);
}

static inline unsigned int k3_exclusive_flags(unsigned int old)
{
	old = k3_abi_drop(old, FS_SYNC_FL);
	old = k3_abi_drop(old, FS_IMMUTABLE_FL);
	old = k3_abi_drop(old, FS_APPEND_FL);
	old = k3_abi_drop(old, FS_NODUMP_FL);
	old = k3_abi_drop(old, FS_NOATIME_FL);
	old = k3_abi_drop(old, FS_DAX_FL);
	return k3_abi_drop(old, FS_PROJINHERIT_FL);
}
#endif
