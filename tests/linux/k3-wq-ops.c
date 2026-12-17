/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/sched.h>
#include <linux/overflow.h>
#include <asm/k3_wq_native.h>

struct flex_probe { int count; __k3_u54 values[]; };
_Static_assert(struct_size_t(struct flex_probe, values, 2) == sizeof(struct flex_probe) + 4);
_Static_assert(struct_size_t(struct flex_probe, values, ULONG_MAX) == ULONG_MAX);

int k3_wq_ops(void);
int k3_wq_ops(void)
{
    struct flex_probe *p = 0;
    volatile unsigned long count = 2;
    if (struct_size(p, values, count++) != sizeof(*p) + 4 || count != 3)
        return 1;
    count = ULONG_MAX;
    if (flex_array_size(p, values, count) != ULONG_MAX)
        return 2;
    count = ULONG_MAX / 2;
    if (struct_size(p, values, count) != ULONG_MAX)
        return 3;

    struct workqueue_attrs attrs = { .nice = -2, .affn_strict = true };
    unsigned long hash = k3_wq_hash(&attrs);
    cpumask_set_cpu(0, attrs.cpumask);
    if (hash != k3_wq_hash(&attrs))
        return 4;
    cpumask_set_cpu(0, attrs.__pod_cpumask);
    if (hash == k3_wq_hash(&attrs))
        return 5;
    attrs.affn_strict = false;
    hash = k3_wq_hash(&attrs);
    cpumask_clear_cpu(0, attrs.cpumask);
    if (hash == k3_wq_hash(&attrs))
        return 6;
    __k3_u54 counter = { ULONG_MAX - 9, ULONG_MAX }, stamp;
    unsigned long irq = arch_local_irq_save();
    k3_wq_stamp(&stamp, &counter);
    k3_wq_stat(&counter, 1000);
    if (!arch_irqs_disabled())
        return 7;
    arch_local_irq_restore(irq);
    if (counter.low != 990 || counter.high || k3_wq_below_threshold(counter, stamp, 1) ||
        !k3_wq_below_threshold(counter, stamp, 2))
        return 8;
    if (k3_wq_below_threshold((__k3_u54){0, 1000}, (__k3_u54){0, 0}, ULONG_MAX))
        return 9;
    return 0;
}
