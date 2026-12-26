// SPDX-License-Identifier: GPL-2.0-only
#include <linux/mm.h>

int main(void)
{
    struct folio f = { 0 };
    struct page *tail = &f.__page_1;

    /* LRU and slab pointers alias the old binary tag field. No residue
     * in that union may turn a plain page into a tail. */
    for (int i = -4; i <= 4; ++i) {
        tail->compound_head = i;
        if (PageTail(tail) || PageCompound(tail) || compound_head(tail) != tail)
            return -75;
        set_compound_head(tail, &f.page);
        if (!PageTail(tail) || !PageCompound(tail) ||
            page_folio(tail) != &f || tail->compound_head != (unsigned long)i)
            return -76;
        clear_compound_head(tail);
        if (PageTail(tail) || page_folio(tail) != (struct folio *)tail ||
            tail->compound_head != (unsigned long)i)
            return -77;
    }
    f.page.page_type=UINT_MAX;
    if(page_has_type(&f.page) || page_type_has_type(0))return -71;
    for(unsigned int id=PGTY_buddy;id<=PGTY_large_kmalloc;id++){
        unsigned int raw=K3_PAGE_TYPE_ENCODE(id);
        if(!page_type_has_type(raw) || k3_page_type_id(raw)!=id ||
           k3_page_type_id(raw+K3_PAGE_TYPE_UNIT-1)!=id)return -72;
    }
    __SetPageBuddy(&f.page);
    if(!PageBuddy(&f.page) || PageOffline(&f.page))return -73;
    __ClearPageBuddy(&f.page);
    if(f.page.page_type!=UINT_MAX || PageBuddy(&f.page))return -74;
    return 42;
}
