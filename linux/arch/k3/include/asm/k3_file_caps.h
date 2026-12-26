/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_FILE_CAPS_H
#define K3_FILE_CAPS_H
#include <asm/k3_cap_wire.h>
#include <linux/securebits.h>

/* Check the complete external record before using or copying any field. */
static inline bool k3_cap_record(const void *buf, int size)
{
	const unsigned char *cells = buf;

	if (size != XATTR_CAPS_SZ_1 && size != XATTR_CAPS_SZ_2 &&
	    size != XATTR_CAPS_SZ_3)
		return false;
	for (int i = 0; i < size; i++)
		if (cells[i] > 255)
			return false;
	return true;
}

static inline unsigned long k3_cap_read(__le32 field)
{
	unsigned long value;

	if (!k3_wire_get(field.octets, 4, 0, 32, &value))
		__builtin_trap();
	return value;
}

static inline __le32 k3_cap_write(unsigned long value)
{
	__le32 field = {0};

	if (!k3_wire_put(field.octets, 4, 0, 32, value))
		__builtin_trap();
	return field;
}

static inline bool k3_file_cap_sets(struct cpu_vfs_cap_data *dst,
				    const struct vfs_cap_data *src, bool v1)
{
	u32 zero = {0};

	return k3_cap_import(&dst->permitted, &src->data[0].permitted,
			     v1 ? &zero : &src->data[1].permitted) &&
	       k3_cap_import(&dst->inheritable, &src->data[0].inheritable,
			     v1 ? &zero : &src->data[1].inheritable);
}

/* The prctl number encodes pairs of policy and lock bits. Internally each
 * pair occupies two Boolean trits. Reject changes to either locked trit. */
static const unsigned long k3_secure_weight[] = {
	1, 2, 4, 8, 16, 32, 64, 128, 256, 512, 1024, 2048
};

static inline bool k3_secure_decode(unsigned long old, unsigned long arg,
				    unsigned long *result)
{
	unsigned long value = 0;
	unsigned long locks = old & SECURE_ALL_LOCKS;
	unsigned long protected = locks | (locks >> 1);

	if (arg >= 4096)
		return false;
	for (int i = SECURE_EXEC_DENY_INTERACTIVE_LOCKED; i >= 0; i--) {
		if (arg >= k3_secure_weight[i]) {
			arg -= k3_secure_weight[i];
			value += 1UL << i;
		}
	}
	if ((old & protected) != (value & protected))
		return false;
	*result = value;
	return true;
}

static inline bool k3_secure_unprivileged(unsigned long old, unsigned long next)
{
	const unsigned long restricted = SECBIT_NOROOT | SECBIT_NO_SETUID_FIXUP |
		SECBIT_KEEP_CAPS | SECBIT_NO_CAP_AMBIENT_RAISE;
	const unsigned long mask = restricted | (restricted << 1);

	return old != next && (old & mask) == (next & mask);
}

static inline unsigned long k3_secure_encode(unsigned long value)
{
	unsigned long arg = 0;

	for (int i = 0; i <= SECURE_EXEC_DENY_INTERACTIVE_LOCKED; i++)
		if (value & (1UL << i))
			arg += k3_secure_weight[i];
	return arg;
}
#endif
