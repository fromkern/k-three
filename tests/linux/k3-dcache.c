// SPDX-License-Identifier: GPL-2.0-only
#include <linux/sched.h>
#include <linux/fs.h>
#include <linux/mnt_namespace.h>
#include "../../../fs/mount.h"

/* upstream index */

static struct mount mounted;
static struct dentry entry;
static struct hlist_bl_head buckets[8];

int main(void)
{
	unsigned int types[] = { DCACHE_MISS_TYPE, DCACHE_WHITEOUT_TYPE,
		DCACHE_DIRECTORY_TYPE, DCACHE_AUTODIR_TYPE, DCACHE_REGULAR_TYPE,
		DCACHE_SPECIAL_TYPE, DCACHE_SYMLINK_TYPE };
	int i, j;

	if (DNAME_INLINE_LEN < 15)
		return 1;
	for (i = 0; i < 7; i++) {
		entry.d_flags = DCACHE_NORCU | types[i];
		if (__d_entry_type(&entry) != types[i])
			return 2;
		for (j = 0; j < i; j++)
			if (types[j] == types[i])
				return 3;
	}
	mounted.mnt_pprev_for_sb = (struct mount **)ULONG_MAX;
	set_write_hold(&mounted);
	if (!test_write_hold(&mounted) ||
	    (unsigned long)mounted.mnt_pprev_for_sb != ULONG_MAX)
		return 4;
	clear_write_hold(&mounted);
	if (test_write_hold(&mounted) ||
	    (unsigned long)mounted.mnt_pprev_for_sb != ULONG_MAX)
		return 5;
	dentry_hashtable = buckets;
	k3_d_hash_mask = 7;
	if (d_hash(8) != buckets || d_hash(15) != buckets + 7 ||
	    d_hash(ULONG_MAX) != buckets + 2)
		return 6;
	return 42;
}
