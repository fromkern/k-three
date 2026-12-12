/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/range.h>
#include <linux/percpu-refcount.h>
#include <linux/shrinker.h>

_Static_assert(SHRINK_STOP == 7625597484986UL);
_Static_assert(SHRINK_EMPTY == 7625597484985UL);
_Static_assert(SHRINKER_UNIT_BITS == 27);
_Static_assert(sizeof(((struct shrinker_info_unit *)0)->map) == 1);
_Static_assert(sizeof(((struct shrinker_info_unit *)0)->nr_deferred) == 27 * sizeof(atomic_long_t));

int k3_range_ops(void);
int k3_range_ops(void)
{
    struct range all = { 0, 7625597484986UL };
    struct range middle = { 3812798742492UL, 3812798742495UL };
    struct range last = { 7625597484986UL, 7625597484986UL };
    struct range empty = { 123, 122 };
    __k3_u54 length = range_len(&all);
    if (length.high != 1 || length.low) return 1;
    length = range_len(&middle);
    if (length.high || length.low != 4) return 2;
    length = range_len(&last);
    if (length.high || length.low != 1) return 3;
    length = range_len(&empty);
    if (length.high || length.low) return 4;
    if (!range_contains(&all, &middle) || !range_contains(&all, &last)) return 5;
    if (!range_overlaps(&all, &last) || range_overlaps(&middle, &last)) return 6;
    if (range_contains(&last, &all) || range_contains(&middle, &all)) return 7;
    struct percpu_ref ref;
    unsigned long *out = NULL;
    ref.percpu_count_ptr = 7625597484986UL;
    smp_store_release(&ref.mode, 0UL);
    if (!__ref_is_percpu(&ref, &out) || (unsigned long)out != ref.percpu_count_ptr) return 8;
    out = NULL;
    smp_store_release(&ref.mode, __PERCPU_REF_ATOMIC);
    if (__ref_is_percpu(&ref, &out) || percpu_ref_is_dying(&ref)) return 9;
    smp_store_release(&ref.mode, __PERCPU_REF_ATOMIC_DEAD);
    if (__ref_is_percpu(&ref, &out) || !percpu_ref_is_dying(&ref) || out) return 10;
    smp_store_release(&ref.mode, __PERCPU_REF_DEAD);
    if (__ref_is_percpu(&ref, &out) || !percpu_ref_is_dying(&ref)) return 11;
    smp_store_release(&ref.mode, 0UL);
    if (!__ref_is_percpu(&ref, &out) || (unsigned long)out != 7625597484986UL) return 12;
    return 0;
}
