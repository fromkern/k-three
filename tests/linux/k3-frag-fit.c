// SPDX-License-Identifier: GPL-2.0-only
#include <linux/mm.h>
#include <linux/page_frag_cache.h>

int main(void)
{
	struct page_frag_cache nc;
	unsigned int offset = 123;
	unsigned long top = ULONG_MAX - PAGE_SIZE + 1;

	page_frag_cache_init(&nc);
	if (nc.pagecnt_bias || nc.offset || page_frag_cache_is_pfmemalloc(&nc))
		return -1;
	nc.page_address = top;
	nc.pagecnt_bias = PAGE_SIZE + 1;
	nc.pfmemalloc = true;
	if (!page_frag_cache_is_pfmemalloc(&nc) || nc.page_address != top)
		return -2;
	if (K3_FRAG_CELLS(PAGE_FRAG_CACHE_MAX_ORDER) != 59049UL ||
	    !k3_frag_fit(top, 728, 729, 1, 1, &offset) || offset != 728)
		return -3;
	if (k3_frag_fit(top, 728, 729, 3, 1, &offset) ||
	    k3_frag_fit(top, 0, 729, 1, ULONG_MAX, &offset) || offset != 728)
		return -4;
	if (!k3_frag_fit(729, 1, 729, 64, 690, &offset) || offset != 39 ||
	    k3_frag_fit(729, 1, 729, 64, 691, &offset))
		return -5;
	if (k3_frag_fit(729, 0, 729, 0, 1, &offset) ||
	    k3_frag_fit(729, 0, 729, 1, 0, &offset))
		return -6;
	return 42;
}
