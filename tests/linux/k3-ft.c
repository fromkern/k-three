// SPDX-License-Identifier: GPL-2.0
#include <linux/fs.h>
static const unsigned int op_flags[] = { IOP_FASTPERM, IOP_LOOKUP, IOP_NOFOLLOW,
	IOP_XATTR, IOP_DEFAULT_READLINK, IOP_MGTIME, IOP_CACHED_LINK };

int main(void)
{
	static const unsigned char expected[] = { 0, 8, 4, 2, 6, 1, 12, 10 };
	for (unsigned int i = 0; i < 8; i++)
		if (fs_ftype_to_dtype(i) != expected[i] ||
		    fs_umode_to_ftype(expected[i] * 4096 + 07777) != i ||
		    fs_umode_to_dtype(expected[i] * 4096 + 0755) != expected[i])
			return 1;
	if (fs_ftype_to_dtype(8) || fs_umode_to_dtype(034000))
		return 2;
	for (unsigned int i = 0; i < 7; i++) {
		if (op_flags[i] != (1U << i))
			return 3;
		for (unsigned int j = 0; j < 7; j++)
			if (!!(op_flags[i] & op_flags[j]) != (i == j))
				return 4;
	}
	return 42;
}
