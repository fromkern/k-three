// SPDX-License-Identifier: GPL-2.0-only
#include <linux/mm.h>
#include <linux/vmstat.h>
#include <linux/page-isolation.h>
#include "internal.h"
#include "shuffle.h"
#include "page_reporting.h"

/* Backing storage for one zone. No test definitions enter the kernel image. */
struct page *mem_map;
unsigned long max_mapnr;
struct pglist_data contig_page_data;
atomic_long_t vm_zone_stat[NR_VM_ZONE_STAT_ITEMS];
int page_group_by_mobility_disabled;

/* upstream functions */

static struct page pages[27];
static unsigned long metadata[2];

int main(void)
{
	struct zone *zone = &contig_page_data.node_zones[ZONE_NORMAL];
	unsigned long siblings[2];
	unsigned long skip = BIT(PB_compact_skip);

	mem_map = pages;
	max_mapnr = 27;
	zone->spanned_pages = 27;
	zone->pageblock_flags = metadata;
	if (k3_alloc_wmark(ALLOC_CPUSET | ALLOC_WMARK_HIGH) != WMARK_HIGH ||
	    k3_alloc_wmark(ALLOC_WMARK_LOW | ALLOC_KSWAPD) != WMARK_LOW ||
	    (GFP_BOOT_MASK & (__GFP_RECLAIM | __GFP_IO | __GFP_FS)))
		return -1;
	for (unsigned int i = 0; i < 4; i++) {
		unsigned long pfn = i * pageblock_nr_pages;

		__set_pfnblock_flags_mask(pages, pfn, skip, skip);
		__set_pfnblock_flags_mask(pages, pfn, k3_pb_encode(i), PAGEBLOCK_MIGRATETYPE_MASK);
	}
	for (unsigned int i = 0; i < 4; i++) {
		unsigned long pfn = i * pageblock_nr_pages;

		if (get_pfnblock_migratetype(pages, pfn) != i ||
		    __get_pfnblock_flags_mask(pages, pfn, skip) != skip)
			return -2;
	}
	for (int i = 0; i < 27; i++)
		pages[i].page_type = UINT_MAX;
	for (int i = 0; i < 3; i++)
		INIT_LIST_HEAD(&zone->free_area[i].free_list[MIGRATE_UNMOVABLE]);
	if (expand(zone, pages, 0, 3, MIGRATE_UNMOVABLE) != 26)
		return -3;
	for (unsigned int order = 0; order < 3; order++) {
		unsigned long size = 1UL << order;
		struct list_head *head = &zone->free_area[order].free_list[MIGRATE_UNMOVABLE];

		if (zone->free_area[order].nr_free != 2 ||
		    head->next != &pages[size].buddy_list ||
		    head->prev != &pages[2 * size].buddy_list)
			return -4;
		if (!k3_free_siblings(zone, pages, 0, order, siblings) ||
		    siblings[0] != size || siblings[1] != 2 * size)
			return -5;
		__ClearPageBuddy(&pages[2 * size]);
		if (k3_free_siblings(zone, pages, 0, order, siblings))
			return -6;
		__SetPageBuddy(&pages[2 * size]);
	}
	zone->spanned_pages = 26;
	if (k3_free_siblings(zone, pages, 0, 2, siblings))
		return -7;
	zone->spanned_pages = 27;
	INIT_LIST_HEAD(&zone->free_area[3].free_list[MIGRATE_UNMOVABLE]);
	/* One missing sibling must leave both of the others on their lists. */
	__del_page_from_free_list(&pages[2], zone, 0, MIGRATE_UNMOVABLE);
	__free_one_page(pages, 0, zone, 0, MIGRATE_UNMOVABLE, FPI_NONE);
	if (zone->free_area[0].nr_free != 2 || !PageBuddy(&pages[1]) ||
	    !PageBuddy(&pages[0]) || buddy_order(pages) != 0)
		return -8;
	/* Returning the rightmost child must now coalesce all three levels. */
	__free_one_page(&pages[2], 2, zone, 0, MIGRATE_UNMOVABLE, FPI_NONE);
	if (zone->free_area[3].nr_free != 1 || !PageBuddy(&pages[0]) ||
	    buddy_order(pages) != 3 || zone->free_area[3].free_list[0].next != &pages[0].buddy_list)
		return -9;
	for (int i = 0; i < 3; i++)
		if (zone->free_area[i].nr_free || !list_empty(&zone->free_area[i].free_list[0]))
			return -10;
	return 42;
}
