/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_ENCODED_PAGE_H
#define K3_ENCODED_PAGE_H
/* A struct page pointer has no spare trits. The batch owns both cells
 * until release. It must never be overlaid on a plain page pointer array. */
struct page;
struct encoded_page {
    unsigned long payload;
    unsigned long flags;
};
typedef struct encoded_page encoded_page_t;
#define ENCODED_PAGE_BIT_DELAY_RMAP 1UL
#define ENCODED_PAGE_BIT_NR_PAGES_NEXT 3UL
#define ENCODED_PAGE_BITS 4UL

static inline encoded_page_t encode_page(struct page *page, unsigned long flags)
{
    if (flags > ENCODED_PAGE_BITS || flags == 2UL) __builtin_trap();
    encoded_page_t entry = { (unsigned long)page, flags };
    return entry;
}
static inline unsigned long encoded_page_flags(encoded_page_t entry)
{
    return entry.flags;
}
static inline struct page *encoded_page_ptr(encoded_page_t entry)
{
    return (struct page *)entry.payload;
}
static inline encoded_page_t encode_nr_pages(unsigned long nr)
{
    /* A count must never look like a page with a following count when a
     * free batch is split at its last entry. */
    encoded_page_t entry = { nr, 0 };
    return entry;
}
static inline unsigned long encoded_nr_pages(encoded_page_t entry)
{
    return entry.payload;
}
#endif
