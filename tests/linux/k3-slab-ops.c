/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/slab.h>
#include <asm/k3_large_gfp.h>
#include <asm/k3_slab_geometry.h>

int k3_slab_ops(void);
int k3_slab_ops(void)
{
    size_t previous = 0;
    size_t limit = 9;
    size_t next = 10;
    void *high_page = (void *)3812798742858UL;

    _Static_assert(KMALLOC_MIN_SIZE == 9 && KMALLOC_MAX_CACHE_SIZE == 2187);
    _Static_assert(KMALLOC_SHIFT_LOW == 2 && KMALLOC_SHIFT_HIGH == 7);
    _Static_assert(sizeof(kmem_buckets) == 8);
    _Static_assert(KMALLOC_MAX_SIZE == (1UL << KMALLOC_SHIFT_MAX));
    if (kmalloc_index(0) != 0 || kmalloc_index(1) != 2) return 1;
    for (unsigned int i = 2; i <= 7; ++i) {
        if (__kmalloc_index(previous + 1, false) != i) return 2;
        if (kmalloc_index(limit) != i) return 3;
        previous = limit;
        limit *= 3;
    }
    if (kmalloc_index(next++) != 3 || next != 11) return 4;
    if (kmalloc_type(0, 1) != KMALLOC_NORMAL) return 5;
    if (kmalloc_type(__GFP_RECLAIMABLE, 2) != KMALLOC_RECLAIM) return 6;
    if (k3_kmalloc_checked(NULL, 123) != NULL) return 7;
    if (k3_kmalloc_checked(ZERO_SIZE_PTR, 0) != ZERO_SIZE_PTR) return 8;
    if (k3_kmalloc_checked((void *)27, 9) != (void *)27) return 9;
    if (k3_kmalloc_checked(high_page, 2188) != high_page) return 10;
    gfp_t valid = GFP_KERNEL | __GFP_COMP | __GFP_ZERO;
    if (k3_large_gfp(valid | __GFP_DMA32 | __GFP_HIGHMEM) != valid) return 11;
    if (k3_large_gfp(__GFP_BITS_MASK) !=
        __GFP_BITS_MASK - __GFP_DMA32 - __GFP_HIGHMEM) return 12;
    if (get_order(2188) != 2 || get_order(6561) != 2 || get_order(6562) != 3) return 13;
    unsigned long snapshot = k3_slab_pack(0, 32767, true);
    if (k3_slab_used(snapshot) || k3_slab_capacity(snapshot) != 32767 ||
        !k3_slab_frozen(snapshot)) return 14;
    snapshot = k3_slab_pack(32767, 32767, false);
    if (k3_slab_used(snapshot) != 32767 || k3_slab_capacity(snapshot) != 32767 ||
        k3_slab_frozen(snapshot)) return 15;
    snapshot = k3_slab_change(snapshot, -32766, true);
    if (k3_slab_used(snapshot) != 1 || !k3_slab_frozen(snapshot)) return 16;
    snapshot = k3_slab_full(snapshot, false);
    if (k3_slab_used(snapshot) != 32767 || k3_slab_frozen(snapshot)) return 17;
    void **head = (void **)high_page;
    unsigned long id = ULONG_MAX;
    unsigned long irq = arch_local_irq_save();
    if (k3_slab_try_update(&head, &id, high_page, 0, NULL, 1)) return 18;
    if (k3_slab_try_update(&head, &id, NULL, ULONG_MAX, NULL, 0)) return 19;
    if (head != high_page || id != ULONG_MAX) return 20;
    if (!k3_slab_try_update(&head, &id, high_page, ULONG_MAX, NULL, 0)) return 21;
    if (head || id || !arch_irqs_disabled()) return 22;
    arch_local_irq_restore(irq);
    return 0;
}
