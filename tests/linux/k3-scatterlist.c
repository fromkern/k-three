// SPDX-License-Identifier: GPL-2.0-only
#include <linux/errno.h>
#include <linux/slab.h>
#include <linux/scatterlist.h>
#include <linux/highmem.h>

/* upstream scatterlist functions */

/* Exercise the allocator callback interface with a bounded pool. */
static struct scatterlist pool[9];
static unsigned int capacity, acquired, released, bad_free;

static struct scatterlist *acquire(unsigned int nents, gfp_t gfp)
{
	struct scatterlist *sg = pool + acquired;

	if (gfp != GFP_KERNEL || nents > capacity - acquired)
		return NULL;
	acquired += nents;
	return sg;
}

static void release(struct scatterlist *sg, unsigned int nents)
{
	if (sg != pool + released || nents > acquired - released)
		bad_free++;
	released += nents;
}

int main(void);
int main(void)
{
	struct sg_table table;
	struct sg_mapping_iter m = {};
	struct sg_dma_page_iter dma;
	__k3_u54 len = { 0, 0 };

	capacity = 8;
	if (__sg_alloc_table(&table, 0, 3, NULL, 0, GFP_KERNEL, acquire) != -EINVAL)
		return 1;
	if (__sg_alloc_table(&table, 6, 3, NULL, 0, GFP_KERNEL, acquire))
		return 2;
	if (acquired != 8 || table.sgl != pool || table.nents != 6 ||
	    table.orig_nents != 6 || sg_nents(pool) != 6 ||
	    sg_next(pool + 1) != pool + 3 || sg_next(pool + 4) != pool + 6 ||
	    !sg_is_last(pool + 7) || sg_next(pool + 7))
		return 3;

	/* The requested length exceeds a natural word and crosses a chain. */
	pool[0].length = ULONG_MAX;
	pool[1].length = 1;
	pool[3].length = 1;
	if (sg_nents_for_len(pool, len))
		return 4;
	len.high = 1;
	if (sg_nents_for_len(pool, len) != 2)
		return 5;
	len.low = 1;
	if (sg_nents_for_len(pool, len) != 3)
		return 6;
	len.low = 2;
	if (sg_nents_for_len(pool, len) != -EINVAL)
		return 7;

	pool[0].offset = 2;
	if (sg_page_count(pool) != ULONG_MAX / PAGE_SIZE + 2)
		return 8;
	pool[0].offset = 2 * PAGE_SIZE - 1;
	pool[0].length = 3;
	sg_dma_len(pool) = 3;
	__sg_page_iter_start(&dma.base, pool, 1, 2);
	if (!__sg_page_iter_dma_next(&dma) || __sg_page_iter_dma_next(&dma))
		return 9;
	__sg_page_iter_start(&m.piter, pool, 1, 0);
	if (!sg_miter_get_next_page(&m) || m.piter.sg_pgoffset != 1 ||
	    m.__offset != PAGE_SIZE - 1 || m.__remaining != 1)
		return 10;
	m.__remaining = 0;
	if (!sg_miter_get_next_page(&m) || m.piter.sg_pgoffset != 2 ||
	    m.__offset || m.__remaining != 2)
		return 11;
	m.__remaining = 0;
	if (sg_miter_get_next_page(&m))
		return 12;
	__sg_free_table(&table, 3, 0, release, table.orig_nents);
	if (bad_free || table.sgl || released != acquired)
		return 13;

	/* The failed third allocation leaves the second chain slot unused. */
	capacity = 6;
	acquired = released = 0;
	if (__sg_alloc_table(&table, 6, 3, NULL, 0, GFP_KERNEL, acquire) != -ENOMEM ||
	    acquired != 6 || table.orig_nents != 5 || table.nents != 5)
		return 14;
	__sg_free_table(&table, 3, 0, release, table.orig_nents);
	if (bad_free || table.sgl || released != acquired)
		return 15;
	return 42;
}
