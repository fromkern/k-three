/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_SLAB_GEOMETRY_H
#define K3_SLAB_GEOMETRY_H

/* The SLUB counter snapshot must stay a single atomic word. The low and
 * middle 13-trit fields hold usage and capacity. The last trit is frozen.
 * Keep the upstream 32767-object bound, including for debug bitmaps. */
#define K3_SLAB_RADIX 1594323UL
static inline unsigned long k3_slab_pack(unsigned int used, unsigned int total, bool frozen)
{
    if (used > total || total > 32767)
        __builtin_trap();
    return used + K3_SLAB_RADIX * (total + K3_SLAB_RADIX * frozen);
}
static inline unsigned int k3_slab_used(unsigned long counters)
{
    return counters % K3_SLAB_RADIX;
}
static inline unsigned int k3_slab_capacity(unsigned long counters)
{
    return counters / K3_SLAB_RADIX % K3_SLAB_RADIX;
}
static inline bool k3_slab_frozen(unsigned long counters)
{
    return counters / K3_SLAB_RADIX / K3_SLAB_RADIX != 0;
}

/* Compute the desired value from the exact snapshot used by the
 * freelist compare/exchange. Never reread the live slab during a retry. */
static inline unsigned long k3_slab_change(unsigned long snapshot, int delta, bool frozen)
{
    int used = (int)k3_slab_used(snapshot) + delta;
    if (used < 0)
        __builtin_trap();
    return k3_slab_pack(used, k3_slab_capacity(snapshot), frozen);
}
static inline unsigned long k3_slab_full(unsigned long snapshot, bool frozen)
{
    unsigned int total = k3_slab_capacity(snapshot);
    return k3_slab_pack(total, total, frozen);
}

#include <asm/irqflags.h>
#ifdef CONFIG_SMP
#error CPU freelist transactions require native remote exclusion on SMP
#endif
/* UP only. Test both cells while local IRQs are masked. A recycled
 * pointer with a changed transaction ID must fail without any stores. */
static inline bool k3_slab_try_update(void ***slot, unsigned long *id,
                                      void *expected, unsigned long old_id,
                                      void *replacement, unsigned long new_id)
{
    unsigned long flags = arch_local_irq_save();
    bool match = *slot == expected && *id == old_id;
    if (match) {
        *slot = replacement;
        *id = new_id;
    }
    arch_local_irq_restore(flags);
    return match;
}
#endif
