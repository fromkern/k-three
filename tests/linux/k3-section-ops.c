/* SPDX-License-Identifier: EUPL-1.2 */
#include <asm/sections.h>
#include <linux/interrupt.h>

int k3_section_ops(void);
int k3_section_ops(void)
{
    struct irq_affinity_desc desc;
    void *first = (void *)3812798742492UL;
    void *limit = (void *)3812798742497UL;
    void *last = (void *)7625597484986UL;
    _Static_assert(sizeof(&__nosave_begin) == 1 && sizeof(&__nosave_end) == 1);

    if (!memory_contains(first, limit, first, 5)) return 1;
    if (memory_contains(first, limit, first, 6)) return 2;
    if (!memory_contains(first, limit, limit, 0)) return 3;
    if (memory_contains(first, limit, last, 1)) return 4;
    if (memory_intersects(first, limit, (void *)3812798742491UL, 1)) return 5;
    if (!memory_intersects(first, limit, (void *)3812798742491UL, 2)) return 6;
    if (memory_intersects(first, limit, limit, 1)) return 7;
    if (!memory_intersects(limit, last, (void *)7625597484985UL, 2)) return 8;
    if (memory_contains(limit, last, (void *)7625597484985UL, 2)) return 9;
    desc.is_managed = true;
    if (!desc.is_managed) return 10;
    desc.is_managed = false;
    return desc.is_managed;
}
