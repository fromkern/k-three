/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_FOLIO_ORDER_H
#define K3_FOLIO_ORDER_H
/* Linux reserves the first eight positions in the first tail page.
 * Store the order as an ordinal. Even 21 (the whole address space at
 * 729 cells per page) cannot carry into a flag in position eight. */
static inline unsigned int k3_folio_order(unsigned long flags)
{
    return flags % 6561UL;
}
static inline unsigned long k3_folio_with_order(unsigned long flags, unsigned int order)
{
    if (order > 21)
        __builtin_trap();
    return flags - k3_folio_order(flags) + order;
}
#endif
