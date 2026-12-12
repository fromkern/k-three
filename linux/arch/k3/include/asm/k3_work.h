/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_NATIVE_WORK_H
#define K3_NATIVE_WORK_H
#include <linux/workqueue_types.h>
#include <asm/irqflags.h>
#include <asm/barrier.h>
#include <asm/bitops.h>
#if defined(CONFIG_SMP) || defined(CONFIG_PREEMPTION)
#error K3 workqueue ownership requires a single nonpreemptible executor
#endif

/* The low digits are Boolean trits. A natural number above them holds
 * either a flush color or a disable depth. Never apply lattice operations
 * to the entire cell: the natural field can contain negative balanced trits.
 * Owner is an untagged address while queued, otherwise a pool ID plus one.
 * Zero denotes no previous pool, also for statically initialized work.
 */
#define K3_WORK_RADIX (1UL << (WORK_STRUCT_FLAG_BITS + 1))
#define K3_WORK_DEPTH_MAX 65535U
#define WORK_OFFQ_POOL_NONE 2147483647U
#define WORK_OFFQ_BH (1UL << WORK_STRUCT_FLAG_BITS)
#define WORK_STRUCT_NO_POOL 0UL
#define K3_WORK_INIT_OWNER(work) ((work)->k3_owner = 0)

struct k3_work_snapshot {
    unsigned long data;
    unsigned long owner;
};

static inline unsigned long work_low_flags(unsigned long data)
{
    return data % K3_WORK_RADIX;
}

static inline unsigned int k3_work_payload(unsigned long data)
{
    return data / K3_WORK_RADIX;
}

static inline unsigned long k3_work_color(unsigned int color)
{
    if (color >= WORK_NR_COLORS) __builtin_trap();
    return color * K3_WORK_RADIX;
}

static inline unsigned long k3_work_offq(unsigned int depth, unsigned long flags)
{
    if (depth > K3_WORK_DEPTH_MAX || (flags && flags != WORK_OFFQ_BH))
        __builtin_trap();
    return depth * K3_WORK_RADIX + flags;
}

static inline unsigned long k3_work_pool_owner(unsigned int pool)
{
    if (pool > WORK_OFFQ_POOL_NONE) __builtin_trap();
    return pool == WORK_OFFQ_POOL_NONE ? 0UL : (unsigned long)pool + 1UL;
}

static inline unsigned int k3_work_pool_id(unsigned long owner)
{
    if (owner > WORK_OFFQ_POOL_NONE) __builtin_trap();
    return owner ? owner - 1UL : WORK_OFFQ_POOL_NONE;
}

/* The existing pending-bit protocol still serializes ownership changes.
 * Disable local interrupts for the two-cell snapshot and publication.
 * Requires stable supervisor storage, no NMIs, and no scheduling inside.
 */
static inline void k3_work_publish(struct work_struct *work,
                                   unsigned long owner, unsigned long data)
{
    unsigned long saved = arch_local_irq_save();
    unsigned long old = atomic_long_read(&work->data);
    unsigned long persistent = work_low_flags(old) & WORK_STRUCT_STATIC;
    work->k3_owner = owner;
    barrier();
    atomic_long_set(&work->data, data + persistent);
    arch_local_irq_restore(saved);
}

static inline void k3_work_snapshot(const struct work_struct *work,
                                    struct k3_work_snapshot *state)
{
    unsigned long saved = arch_local_irq_save();
    state->data = atomic_long_read(&work->data);
    barrier();
    state->owner = work->k3_owner;
    arch_local_irq_restore(saved);
}
#endif
