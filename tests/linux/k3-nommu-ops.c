/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/string.h>
#include <linux/mm.h>

struct page *mem_map;
unsigned long max_mapnr;

int k3_nommu_ops(void);
int k3_nommu_ops(void)
{
    struct page pages[4] = { 0 };
    struct vm_area_struct area;
    struct folio folio;
    struct page *page_array[1];
    struct folio *folio_array[1];
    struct page **pp = page_array;
    struct folio **fp = folio_array;
    release_pages_arg arg;
    u8 tag;

    memset(&folio, 0, sizeof(folio));
    mem_map = pages;
    max_mapnr = 4;
    if (!pfn_valid(3) || pfn_valid(4)) return 1;
    if (virt_to_page(2186UL) != &pages[2]) return 2;
    if (page_to_pfn(&pages[3]) != 3 || page_to_virt(&pages[2]) != (void *)1458UL) return 3;
    if (offset_in_page(2186UL) != 728 || offset_in_page(2187UL)) return 4;
    if (offset_in_page(7625597484986UL) != 728) return 5;
    area.vm_start = 729UL;
    area.vm_end = 3645UL;
    if (vma_pages(&area) != 4) return 6;
    if (page_shift(pages) != 6 || page_size(pages) != 729) return 7;
    if (folio_shift(&folio) != 6 || offset_in_folio(&folio, 1457UL) != 728) return 8;
    tag = page_kasan_tag(pages);
    if (tag.octets[0] != 255) return 9;
    arg = k3_release_arg(pp);
    if (arg.pages != pp) return 10;
    arg = k3_release_arg(fp);
    if (arg.folios != fp) return 11;
    if (k3_rss_pages((__k3_s54){ 10460353203L, 0 }) != K3_TOTAL_PAGES) return 12;
    return 0;
}
