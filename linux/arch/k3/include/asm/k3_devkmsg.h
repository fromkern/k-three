/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_DEVKMSG_H
#define K3_DEVKMSG_H
#include <asm/k3_atomic54.h>

/* A /dev/kmsg cursor is a modulo-3^54 sequence, not signed time.
 * Transfer each limb as a residue, including those above the midpoint.
 * k3_atomic54 serializes both cells against local IRQs on the UP port.
 * Only process-context operations access an open file's cursor. */
static inline void k3_devkmsg_set(k3_atomic54_t *cursor, __k3_u54 seq)
{
    __k3_s54 raw = { (int)seq.low, (int)seq.high };
    k3_atomic54_set(cursor, raw);
}

static inline __k3_u54 k3_devkmsg_read(const k3_atomic54_t *cursor)
{
    __k3_s54 raw = k3_atomic54_read(cursor);
    __k3_u54 seq = { (unsigned int)raw.low, (unsigned int)raw.high };
    return seq;
}

/* Keep a nonzero overrun indication even when the record count exceeds
 * the one-cell printk_message.dropped field. The full sequence is kept
 * separately for exact cursor recovery. */
static inline unsigned long k3_devkmsg_lost(__k3_u54 actual, __k3_u54 expected)
{
    unsigned int borrow = actual.low < expected.low;
    if (actual.high - expected.high - borrow)
        return 0UL - 1UL;
    return actual.low - expected.low;
}
#endif
