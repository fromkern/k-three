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
#endif
