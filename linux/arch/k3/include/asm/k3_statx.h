/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_STATX_H
#define K3_STATX_H
#include <asm/k3_open.h>
#include <asm/k3_time_wire.h>
#include <linux/kdev_t.h>
#include <linux/stat.h>

/* statx is an explicit 256-octet interface. Encode into a zeroed kernel
 * record before copying anything to userspace. */
_Static_assert(sizeof(struct statx) == 256, "statx record size");

static inline bool k3_statx_u64(__u64 *out, __k3_u54 value)
{
	unsigned long low = k3_u54_div_word(&value, 4294967296UL);

	return !value.high && k3_wire_put(out->octets, 8, 0, 32, low) &&
	       k3_wire_put(out->octets, 8, 32, 32, value.low);
}

static inline bool k3_statx_stamp(struct statx_timestamp *out, const struct timespec64 *ts)
{
	return k3_time_encode_le64(&ts->tv_sec, &out->tv_sec) &&
	       k3_wire_put(out->tv_nsec.octets, 4, 0, 32, ts->tv_nsec);
}

static inline unsigned long k3_statx_attributes(unsigned long value)
{
	unsigned long result = 0;

#define ATTR_TO_WIRE(name) if (value & K3_ATTR_##name) result += STATX_ATTR_##name
	ATTR_TO_WIRE(COMPRESSED);
	ATTR_TO_WIRE(IMMUTABLE);
	ATTR_TO_WIRE(APPEND);
	ATTR_TO_WIRE(NODUMP);
	ATTR_TO_WIRE(ENCRYPTED);
	ATTR_TO_WIRE(AUTOMOUNT);
	ATTR_TO_WIRE(MOUNT_ROOT);
	ATTR_TO_WIRE(VERITY);
	ATTR_TO_WIRE(DAX);
	ATTR_TO_WIRE(WRITE_ATOMIC);
#undef ATTR_TO_WIRE
	return result;
}

static inline bool k3_statx_encode(struct statx *out, const struct kstat *st,
				   unsigned int uid, unsigned int gid)
{
	__s64 size;

	if (!k3_time_encode_le64(&st->size, &size) ||
	    !k3_statx_stamp(&out->stx_atime, &st->atime) ||
	    !k3_statx_stamp(&out->stx_mtime, &st->mtime) ||
	    !k3_statx_stamp(&out->stx_ctime, &st->ctime) ||
	    !k3_statx_stamp(&out->stx_btime, &st->btime) ||
	    !k3_statx_u64(&out->stx_blocks, st->blocks) ||
	    !k3_statx_u64(&out->stx_subvol, st->subvol) ||
	    !k3_statx_u64(&out->stx_ino, (__k3_u54){ st->ino, 0 }) ||
	    !k3_statx_u64(&out->stx_attributes, (__k3_u54){ k3_statx_attributes(st->attributes), 0 }) ||
	    !k3_statx_u64(&out->stx_attributes_mask, (__k3_u54){ k3_statx_attributes(st->attributes_mask), 0 }) ||
	    !k3_wire_put(out->stx_mode.octets, 2, 0, 16, st->mode))
		return false;
	for (int i = 0; i < 8; ++i)
		out->stx_size.octets[i] = size.octets[i];
	out->stx_mnt_id = st->mnt_id;

#define STATX_FIELD(name, value) \
	if (!k3_wire_put(out->stx_##name.octets, 4, 0, 32, (value))) return false
	STATX_FIELD(mask, k3_abi_drop(st->result_mask, STATX_CHANGE_COOKIE));
	STATX_FIELD(blksize, st->blksize);
	STATX_FIELD(nlink, st->nlink);
	STATX_FIELD(uid, uid);
	STATX_FIELD(gid, gid);
	STATX_FIELD(rdev_major, MAJOR(st->rdev));
	STATX_FIELD(rdev_minor, MINOR(st->rdev));
	STATX_FIELD(dev_major, MAJOR(st->dev));
	STATX_FIELD(dev_minor, MINOR(st->dev));
	STATX_FIELD(dio_mem_align, st->dio_mem_align);
	STATX_FIELD(dio_offset_align, st->dio_offset_align);
	STATX_FIELD(dio_read_offset_align, st->dio_read_offset_align);
	STATX_FIELD(atomic_write_unit_min, st->atomic_write_unit_min);
	STATX_FIELD(atomic_write_unit_max, st->atomic_write_unit_max);
	STATX_FIELD(atomic_write_unit_max_opt, st->atomic_write_unit_max_opt);
	STATX_FIELD(atomic_write_segments_max, st->atomic_write_segments_max);
#undef STATX_FIELD
	return true;
}
#endif
