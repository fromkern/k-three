// SPDX-License-Identifier: GPL-2.0
#include <linux/sched.h>
#include <linux/fs.h>
#include <trace/events/timestamp.h>
#include <asm/k3_statx.h>

/* upstream byte accounting and multigrain dates */

static struct inode node;
static struct kstat st;
static struct statx record;
static const unsigned char expected[] = { /* wire oracle */ };

int main(void)
{
	const unsigned char *actual = (const unsigned char *)&record;
	loff_t amount = { -1, 1 }, single = { 1, 0 };
	struct timespec64 prior = { { -1, 0 }, 999999999 };

	inode_set_bytes(&node, amount);
	__inode_add_bytes(&node, single);
	st.size = __inode_get_bytes(&node);
	if (st.size.low || st.size.high != 1)
		return 1;
	__inode_sub_bytes(&node, single);
	if (__inode_get_bytes(&node).low != -1)
		return 2;
	st.result_mask = STATX_BASIC_STATS + STATX_CHANGE_COOKIE;
	fill_mg_cmtime(&st, STATX_SIZE, &node);
	if (node.i_ctime_nsec || st.result_mask != STATX_BASIC_STATS + STATX_CHANGE_COOKIE -
	    STATX_CTIME - STATX_MTIME)
		return 3;
	st.result_mask = STATX_BASIC_STATS + STATX_CHANGE_COOKIE;
	k3_atomic54_set(&node.i_ctime_sec, prior.tv_sec);
	node.i_ctime_nsec = prior.tv_nsec;
	fill_mg_cmtime(&st, STATX_MTIME, &node);
	fill_mg_cmtime(&st, STATX_CTIME, &node);
	if (node.i_ctime_nsec != I_CTIME_QUERIED + prior.tv_nsec || st.ctime.tv_nsec != prior.tv_nsec)
		return 4;
	st.blksize = PAGE_SIZE;
	st.attributes = K3_ATTR_DAX | K3_ATTR_IMMUTABLE | K3_ATTR_CHANGE_MONOTONIC;
	st.attributes_mask = st.attributes | K3_ATTR_APPEND;
	st.mode = S_IFREG + 0640;
	st.dev = MKDEV(17, 101);
	st.ino = ULONG_MAX;
	st.nlink = 3;
	st.blocks = (__k3_u54){ 4349664324330UL, 2419055UL };
	st.atomic_write_segments_max = 19;
	if (!k3_statx_encode(&record, &st, 4294967295UL, 42))
		return 5;
	for (int i = 0; i < sizeof(record); ++i)
		if (actual[i] != expected[i])
			return 100 + i;
	st.blocks.low++;
	if (k3_statx_encode(&record, &st, 0, 0))
		return 6;
	st.blocks.low--;
	if (k3_statx_encode(&record, &st, 4294967296UL, 0))
		return 7;
	st.ctime.tv_sec.high = LONG_MAX;
	if (k3_statx_encode(&record, &st, 0, 0))
		return 8;
	return 42;
}
