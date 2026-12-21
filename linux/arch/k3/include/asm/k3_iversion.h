/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_IVERSION_H
#define K3_IVERSION_H

#include <asm/k3_atomic54.h>
#include <asm/k3_wire.h>

/* Raw versions have 54 natural trits. Each atomic limb carries its
 * corresponding residue, independently of the other limb's sign. */
static inline __k3_s54 k3_version_cell(__k3_u54 raw)
{
	__k3_s54 cell = { (int)raw.low, (int)raw.high };
	return cell;
}

static inline __k3_u54 k3_version_raw(__k3_s54 cell)
{
	__k3_u54 raw = { (unsigned int)cell.low, (unsigned int)cell.high };
	return raw;
}

static inline void inode_set_iversion_raw(struct inode *inode, __k3_u54 val)
{
	k3_atomic54_set(&inode->i_version, k3_version_cell(val));
}

static inline __k3_u54 inode_peek_iversion_raw(const struct inode *inode)
{
	return k3_version_raw(k3_atomic54_read(&inode->i_version));
}

static inline bool k3_version_swap(struct inode *inode, __k3_u54 *expected,
				   __k3_u54 desired)
{
	__k3_s54 old = k3_version_cell(*expected);
	bool ok = k3_atomic54_try_cmpxchg(&inode->i_version, &old,
					 k3_version_cell(desired));
	if (!ok)
		*expected = k3_version_raw(old);
	return ok;
}

static inline void inode_set_max_iversion_raw(struct inode *inode, __k3_u54 val)
{
	__k3_u54 cur = inode_peek_iversion_raw(inode);
	while (cur.high < val.high || (cur.high == val.high && cur.low < val.low)) {
		if (k3_version_swap(inode, &cur, val))
			break;
	}
}

/* Managed versions reserve the low trit for the query marker. */
static inline __k3_u54 k3_version_pack(__k3_u54 val, bool queried)
{
	__k3_u54 raw = { val.low * 3U + queried,
			  val.high * 3U + val.low / 2541865828329UL };
	return raw;
}

static inline __k3_u54 k3_version_unpack(__k3_u54 raw)
{
	__k3_u54 val = { raw.low / 3U + (raw.high % 3U) * 2541865828329UL,
			  raw.high / 3U };
	return val;
}

static inline void inode_set_iversion(struct inode *inode, __k3_u54 val)
{
	inode_set_iversion_raw(inode, k3_version_pack(val, false));
}

static inline void inode_set_iversion_queried(struct inode *inode, __k3_u54 val)
{
	inode_set_iversion_raw(inode, k3_version_pack(val, true));
}

bool inode_maybe_inc_iversion(struct inode *inode, bool force);
__k3_u54 inode_query_iversion(struct inode *inode);

static inline void inode_inc_iversion(struct inode *inode)
{
	inode_maybe_inc_iversion(inode, true);
}

static inline bool inode_iversion_need_inc(struct inode *inode)
{
	__k3_u54 raw = inode_peek_iversion_raw(inode);
	return raw.low % 3U == 1;
}

static inline void inode_inc_iversion_raw(struct inode *inode)
{
	__k3_u54 cur = inode_peek_iversion_raw(inode);
	__k3_u54 next;
	do {
		next.low = cur.low + 1U;
		next.high = cur.high + (next.low == 0);
	} while (!k3_version_swap(inode, &cur, next));
}

static inline __k3_u54 inode_peek_iversion(const struct inode *inode)
{
	return k3_version_unpack(inode_peek_iversion_raw(inode));
}

static inline bool inode_eq_iversion_raw(const struct inode *inode, __k3_u54 old)
{
	__k3_u54 raw = inode_peek_iversion_raw(inode);
	return raw.low == old.low && raw.high == old.high;
}

static inline bool inode_eq_iversion(const struct inode *inode, __k3_u54 old)
{
	__k3_u54 val = inode_peek_iversion(inode);
	return val.low == old.low && val.high == old.high;
}

/* NFS change attribute only. Concatenate the low 32 seconds bits and
 * normalized nanoseconds in Linux's external u64 representation. */
static inline u64 time_to_chattr(const struct timespec64 *t)
{
	__k3_u54 mag;
	int neg = k3_s54_magnitude(&t->tv_sec, &mag);
	unsigned long sec = k3_u54_div_word(&mag, 4294967296UL);
	u64 field = { 0 };
	if (neg && sec)
		sec = 4294967296UL - sec;
	if (!k3_wire_put(field.octets, 8, 0, 32, t->tv_nsec) ||
	    !k3_wire_put(field.octets, 8, 32, 32, sec))
		__builtin_trap();
	return field;
}
#endif
