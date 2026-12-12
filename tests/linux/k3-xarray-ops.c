/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/xarray.h>
#include <asm/k3_folio_unlock.h>

int k3_xarray_ops(void);
int k3_xarray_ops(void)
{
    struct xa_state cursor;
    struct xa_node node;
    void *high = (void *)7625597484978UL;
    void *tagged = xa_tag_pointer(high, 3);
    void *entry = xa_mk_node((struct xa_node *)high);
    if (xa_untag_pointer(tagged) != high || xa_pointer_tag(tagged) != 3 ||
        !xa_is_value(tagged) || xa_is_internal(tagged)) return 1;
    if (!xa_is_node(entry) || !xa_is_internal(entry) || xa_is_err(entry) ||
        xa_to_node(entry) != high || xa_is_advanced(entry)) return 2;
    if (xa_mk_value(0) == NULL || xa_to_value(xa_mk_value(2541865828328UL)) != 2541865828328UL) return 3;
    if (!xa_is_retry(XA_RETRY_ENTRY) || !xa_is_zero(XA_ZERO_ENTRY) ||
        xa_is_advanced(XA_ZERO_ENTRY) || !xa_is_advanced(XA_RETRY_ENTRY)) return 4;
    for (int e = 1; e <= 4095; e = e * 3 + 2) {
        xas_set_err(&cursor, -e);
        if (xas_valid(&cursor) || !xas_frozen(cursor.xa_node) ||
            xa_is_node(cursor.xa_node) || xas_error(&cursor) != -e) return 5;
    }
    if (xa_err(XA_ERROR(-4095)) != -4095 || xa_err(XA_ZERO_ENTRY)) return 6;
    if (XA_CHUNK_SIZE != 27 || XA_MARK_LONGS != 1) return 7;
    cursor.xa_node = XAS_RESTART;
    xas_advance(&cursor, 7625597484986UL);
    if (cursor.xa_offset != 26) return 8;
    cursor.xa_node = &node;
    cursor.xa_offset = 0;
    node.marks[1][0] = 1UL + (1UL << 26);
    if (xas_find_chunk(&cursor, false, XA_MARK_1) != 0 ||
        xas_find_chunk(&cursor, true, XA_MARK_1) != 26) return 9;
    unsigned long flags = (1UL << PG_locked) + (1UL << PG_waiters) + (1UL << 26);
    unsigned long saved = arch_local_irq_save();
    if (!k3_folio_unlock_flags((1UL << PG_locked) + (1UL << PG_uptodate), &flags) ||
        !arch_irqs_disabled()) return 10;
    arch_local_irq_restore(saved);
    if (flags != (1UL << PG_waiters) + (1UL << PG_uptodate) + (1UL << 26)) return 11;
    flags = 1UL << PG_locked;
    if (k3_folio_unlock_flags(flags, &flags) || flags) return 12;
    return 0;
}
