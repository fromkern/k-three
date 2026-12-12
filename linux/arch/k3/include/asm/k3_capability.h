/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_CAPABILITY_H
#define K3_NATIVE_CAPABILITY_H

#include <asm/k3_bitmap.h>
#include <uapi/linux/capability.h>

/* Internal sets have one Boolean trit per defined capability. Never cast
 * these words to the pairs of binary u32 fields in the file and user ABIs.
 * Publication and mutation follow the caller's credential locking rules. */
#define K3_CAP_COUNT (CAP_LAST_CAP + 1)
#if K3_CAP_COUNT <= 27 || K3_CAP_COUNT > 54
#error Review native capability storage and initializers
#endif
typedef struct { unsigned long words[2]; } kernel_cap_t;

/* Native shifts multiply by powers of three. The disjoint masks add without
 * carries. Static compound-literal initialization requires compiler support. */
#define K3_CAP_FS_LO ((1UL << CAP_CHOWN) + (1UL << CAP_DAC_OVERRIDE) + \
                      (1UL << CAP_DAC_READ_SEARCH) + (1UL << CAP_FOWNER) + \
                      (1UL << CAP_FSETID))
#define K3_CAP_FS_HI ((1UL << (CAP_MKNOD - 27)) + (1UL << (CAP_MAC_OVERRIDE - 27)))
#define CAP_EMPTY_SET ((kernel_cap_t) { { 0, 0 } })
#define CAP_FULL_SET ((kernel_cap_t) { { 3812798742493UL, BITMAP_LAST_WORD_MASK(K3_CAP_COUNT) } })
#define CAP_FS_SET ((kernel_cap_t) { { K3_CAP_FS_LO + (1UL << CAP_LINUX_IMMUTABLE), K3_CAP_FS_HI } })
#define CAP_NFSD_SET ((kernel_cap_t) { { K3_CAP_FS_LO + (1UL << CAP_SYS_RESOURCE), K3_CAP_FS_HI } })

static inline unsigned long k3_cap_index(int flag)
{
	if (!cap_valid(flag))
		__builtin_trap();
	return flag;
}

#define cap_clear(c) bitmap_zero((c).words, K3_CAP_COUNT)
#define cap_raise(c, flag) __set_bit(k3_cap_index(flag), (c).words)
#define cap_lower(c, flag) __clear_bit(k3_cap_index(flag), (c).words)
#define cap_raised(c, flag) test_bit(k3_cap_index(flag), (c).words)

static inline kernel_cap_t cap_combine(kernel_cap_t a, kernel_cap_t b)
{
	bitmap_or(a.words, a.words, b.words, K3_CAP_COUNT);
	return a;
}

static inline kernel_cap_t cap_intersect(kernel_cap_t a, kernel_cap_t b)
{
	bitmap_and(a.words, a.words, b.words, K3_CAP_COUNT);
	return a;
}

static inline kernel_cap_t cap_drop(kernel_cap_t a, kernel_cap_t drop)
{
	bitmap_andnot(a.words, a.words, drop.words, K3_CAP_COUNT);
	return a;
}

static inline bool cap_isclear(kernel_cap_t a)
{
	return bitmap_empty(a.words, K3_CAP_COUNT);
}

static inline bool cap_isidentical(kernel_cap_t a, kernel_cap_t b)
{
	return bitmap_equal(a.words, b.words, K3_CAP_COUNT);
}

static inline bool cap_issubset(kernel_cap_t a, kernel_cap_t set)
{
	return bitmap_subset(a.words, set.words, K3_CAP_COUNT);
}

#endif
