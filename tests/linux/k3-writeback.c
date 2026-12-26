// SPDX-License-Identifier: GPL-2.0
#include <linux/sched.h>
#include <linux/fs.h>
#include <linux/mm.h>
#include <linux/pagemap.h>
#include <linux/writeback.h>
#include <linux/backing-dev.h>
#include <asm/irqflags.h>

/* upstream writeback helpers */

static struct bdi_writeback wb;
static struct wb_writeback_work work;
static struct inode node;
static struct writeback_control wbc;

/* In the isolated UP fixture there is no competing thread. Keep the
 * page-tag recheck and trit updates inside one IRQ exclusion interval. */
static unsigned int collect_dirty(void)
{
	unsigned long irq = arch_local_irq_save();
	unsigned int dirty = wb_take_dirty_locked(&node, &node.i_data, &wbc);

	arch_local_irq_restore(irq);
	return dirty;
}

int main(void)
{
	unsigned int preserved = I_SYNC | I_SYNC_QUEUED | I_DIRTY_TIME;

	if (MIN_WRITEBACK_PAGES != 5754)
		return 1;
	global_wb_domain.dirty_limit = 800000;
	wb.avg_write_bandwidth = 100000;
	work.nr_pages = 5753;
	if (writeback_chunk_size(&wb, &work) != 5754)
		return 2;
	work.nr_pages++;
	if (writeback_chunk_size(&wb, &work) != 11508)
		return 3;
	work.nr_pages = LONG_MAX;
	wb.avg_write_bandwidth = 23016;
	if (writeback_chunk_size(&wb, &work) != 17262)
		return 4;
	global_wb_domain.dirty_limit = 46031;
	if (writeback_chunk_size(&wb, &work) != 5754)
		return 5;
	work.tagged_writepages = true;
	if (writeback_chunk_size(&wb, &work) != LONG_MAX)
		return 6;
	work.tagged_writepages = false;
	work.sync_mode = WB_SYNC_ALL;
	if (writeback_chunk_size(&wb, &work) != LONG_MAX)
		return 7;
	jiffies = 2;
	node.dirtied_when = ULONG_MAX;
	if (!inode_dirtied_after(&node, ULONG_MAX - 1) ||
	    inode_dirtied_after(&node, 1))
		return 8;
	node.dirtied_when = 3;
	if (inode_dirtied_after(&node, 1))
		return 9;
	node.i_state = preserved | I_DIRTY;
	if (collect_dirty() != I_DIRTY || node.i_state != preserved)
		return 10;
	node.i_state |= I_DIRTY_DATASYNC | I_PINNING_NETFS_WB;
	node.i_data.i_pages.xa_flags = XA_FLAGS_MARK(PAGECACHE_TAG_DIRTY);
	if (collect_dirty() != I_DIRTY_DATASYNC ||
	    node.i_state != (preserved | I_PINNING_NETFS_WB | I_DIRTY_PAGES) ||
	    wbc.unpinned_netfs_wb)
		return 11;
	node.i_data.i_pages.xa_flags = XA_FLAGS_MARK(PAGECACHE_TAG_WRITEBACK);
	if (collect_dirty() != (I_DIRTY_PAGES | I_PINNING_NETFS_WB) ||
	    node.i_state != preserved || !wbc.unpinned_netfs_wb)
		return 12;
	return 42;
}
