// SPDX-License-Identifier: GPL-2.0-only
#include <linux/mm.h>

int main(void)
{
    struct folio f;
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
