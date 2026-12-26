/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_LIBFS_H
#define K3_LIBFS_H

#include <asm/k3_pagemap.h>
#include <asm/k3_time_wire.h>
#include <linux/errno.h>

/* Normalize SEEK_CUR to SEEK_SET before taking the directory lock. */
static inline bool k3_dir_seek(loff_t *offset, loff_t current_pos, int whence)
{
	if (whence == SEEK_CUR) {
		if (!k3_s54_combine(offset, &current_pos, false, 0, offset))
			return false;
	} else if (whence != SEEK_SET) {
		return false;
	}
	return offset->high > 0 || (!offset->high && offset->low >= 0);
}

static inline loff_t k3_pos_advance(loff_t offset, long step)
{
	loff_t amount = { step, 0 };

	if (!k3_s54_combine(&offset, &amount, false, 0, &offset))
		__builtin_trap();
	return offset;
}

static inline bool k3_dir_countdown(loff_t *count)
{
	*count = k3_pos_advance(*count, -1);
	return !count->high && !count->low;
}

static inline loff_t k3_buffer_position(size_t offset)
{
	__k3_u54 magnitude = { offset, 0 };
	loff_t result;

	k3_s54_from_magnitude(&magnitude, false, &result);
	return result;
}

static inline int k3_buffer_index(loff_t offset, size_t available, size_t *pos)
{
	__k3_u54 magnitude;

	if (k3_s54_magnitude(&offset, &magnitude))
		return -EINVAL;
	*pos = magnitude.high ? available : magnitude.low;
	return 0;
}

static inline bool k3_fs_unpack(u64 field, __k3_u54 *value)
{
	unsigned long low, high;
	__k3_u54 radix = { 4294967296UL, 0 };

	if (!k3_wire_get(field.octets, 8, 0, 32, &low) ||
	    !k3_wire_get(field.octets, 8, 32, 32, &high))
		return false;
	return k3_u54_muladd_shr(&(__k3_u54){ high, 0 }, &radix,
				 &(__k3_u54){ low, 0 }, 0, value);
}

static inline bool k3_fh_component(u32 *out, unsigned long value)
{
	u32 result = { 0 };

	if (!k3_wire_put(result.octets, 4, 0, 32, value))
		return false;
	*out = result;
	return true;
}

static inline bool k3_fh_decode(u64 *ino, u32 field, u32 gen)
{
	unsigned long value, generation;

	if (!k3_wire_get(field.octets, 4, 0, 32, &value) ||
	    !k3_wire_get(gen.octets, 4, 0, 32, &generation))
		return false;
	*ino = k3_dirent_ino(value);
	return true;
}

/* simple_attr callbacks exchange eight octets. There is no ll variadic
 * scalar in T27, so format that one field directly with native T54
 * arithmetic. As for scnprintf, reserve the final cell for NUL. */
static inline void k3_attr_pad(char **dst, char *end, char c, int count)
{
	while (count > 0 && *dst < end) {
		*(*dst)++ = c;
		count--;
	}
}

static inline int k3_attr_width(const char **fmt)
{
	int result = 0;

	while (**fmt >= '0' && **fmt <= '9') {
		if (result < 1000000)
			result = result * 10 + **fmt - '0';
		(*fmt)++;
	}
	return result;
}

static inline int k3_attr_number(char *buf, size_t size, const char *fmt, u64 value)
{
	char *dst = buf, *end = buf + size - 1;
	bool converted = false;

	while (*fmt) {
		if (*fmt != '%' || fmt[1] == '%') {
			if (*fmt == '%')
				fmt++;
			k3_attr_pad(&dst, end, *fmt++, 1);
			continue;
		}
		if (converted)
			return -EINVAL;
		converted = true;
		fmt++;
		bool left = false, zero = false, alt = false, plus = false, space = false;

		while (*fmt == '-' || *fmt == '0' || *fmt == '+' || *fmt == ' ' || *fmt == '#') {
			if (*fmt == '-') left = true;
			if (*fmt == '0') zero = true;
			if (*fmt == '+') plus = true;
			if (*fmt == ' ') space = true;
			if (*fmt == '#') alt = true;
			fmt++;
		}
		int width = k3_attr_width(&fmt);
		int precision = 0;

		if (*fmt == '.') {
			fmt++;
			precision = k3_attr_width(&fmt);
		}
		if (*fmt == 'l' && fmt[1] == 'l')
			fmt += 2;
		else if (*fmt == 'L')
			fmt++;
		else
			return -EINVAL;
		char type = *fmt++, sign = 0;
		int radix = 10;
		__k3_u54 magnitude;

		if (type == 'd' || type == 'i') {
			s64 field;
			__k3_s54 number;

			memcpy(&field, &value, sizeof(field));
			if (!k3_time_decode_le64(&field, &number))
				return -EINVAL;
			if (k3_s54_magnitude(&number, &magnitude))
				sign = '-';
			else if (plus || space)
				sign = plus ? '+' : ' ';
		} else {
			if (type == 'o')
				radix = 8;
			else if (type == 'x' || type == 'X')
				radix = 16;
			else if (type != 'u')
				return -EINVAL;
			if (!k3_fs_unpack(value, &magnitude))
				return -EINVAL;
		}

		const char *digits = type == 'X' ? "0123456789ABCDEF" : "0123456789abcdef";
		char tmp[22];
		int n = 0;
		int prefix = alt && radix == 16 ? 2 :
			     alt && radix == 8 && (magnitude.low || magnitude.high) ? 1 : 0;

		do {
			tmp[n++] = digits[k3_u54_div_word(&magnitude, radix)];
		} while (magnitude.low || magnitude.high);
		if (precision < n)
			precision = n;
		width -= precision + prefix + !!sign;
		if (!left && !zero)
			k3_attr_pad(&dst, end, ' ', width);
		if (sign)
			k3_attr_pad(&dst, end, sign, 1);
		if (prefix)
			k3_attr_pad(&dst, end, '0', 1);
		if (prefix == 2)
			k3_attr_pad(&dst, end, type, 1);
		if (zero && !left)
			k3_attr_pad(&dst, end, '0', width);
		k3_attr_pad(&dst, end, '0', precision - n);
		while (n)
			k3_attr_pad(&dst, end, tmp[--n], 1);
		if (left)
			k3_attr_pad(&dst, end, ' ', width);
	}
	*dst = 0;
	return dst - buf;
}
#endif
