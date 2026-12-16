/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_VM_FLAGS_H
#define K3_VM_FLAGS_H
#include <asm/k3_task_flags.h>
#include <asm/irqflags.h>

#if defined(CONFIG_ARCH_USES_HIGH_VMA_FLAGS) || defined(CONFIG_64BIT) || defined(CONFIG_HAVE_ARCH_USERFAULTFD_MINOR)
#error T27 VMA flags currently cover positions 0 through 31
#endif
/* Distinct VMA type, same 27+5 Boolean trit storage and UP publication
 * primitives as task flags. The VMA lock contract still applies. */
typedef struct { struct k3_task_flags bits; } vm_flags_t;

static inline vm_flags_t k3_vm_bit(unsigned int bit)
{
    vm_flags_t result = { };
    if (bit >= 32)
        __builtin_trap();
    result.bits.words[bit / 27] = 1UL << (bit % 27);
    return result;
}

static inline vm_flags_t k3_vm_none(void)
{
    vm_flags_t result = { };
    return result;
}

static inline vm_flags_t k3_vm_join(vm_flags_t left, vm_flags_t right)
{
    k3_task_flags_set(&left.bits, &right.bits);
    return left;
}

static inline vm_flags_t k3_vm_intersection(const vm_flags_t *src, vm_flags_t mask)
{
    vm_flags_t snapshot;
    k3_task_flags_copy(&snapshot.bits, &src->bits);
    snapshot.bits.words[0] &= mask.bits.words[0];
    snapshot.bits.words[1] &= mask.bits.words[1];
    return snapshot;
}

static inline void k3_vm_store(vm_flags_t *dst, vm_flags_t value)
{
    k3_task_flags_copy(&dst->bits, &value.bits);
}

static inline void k3_vm_modify(vm_flags_t *dst, vm_flags_t set, vm_flags_t clear)
{
    unsigned long irq = arch_local_irq_save();
    k3_task_flags_set(&dst->bits, &set.bits);
    k3_task_flags_clear(&dst->bits, &clear.bits);
    arch_local_irq_restore(irq);
}

static inline _Bool k3_vm_any(const vm_flags_t *src, vm_flags_t mask)
{
    return k3_task_flags_test(&src->bits, &mask.bits);
}

static inline _Bool k3_vm_all(const vm_flags_t *src, vm_flags_t mask)
{
    vm_flags_t snapshot;
    k3_task_flags_copy(&snapshot.bits, &src->bits);
    return (snapshot.bits.words[0] & mask.bits.words[0]) == mask.bits.words[0] &&
           (snapshot.bits.words[1] & mask.bits.words[1]) == mask.bits.words[1];
}

/* mprotect maps MAYREAD..MAYSHARE onto READ..SHARED by four places. */
static inline vm_flags_t k3_vm_permissions(const vm_flags_t *src)
{
    vm_flags_t result;
    k3_task_flags_copy(&result.bits, &src->bits);
    result.bits.words[0] = (result.bits.words[0] >> 4) & 40UL;
    result.bits.words[1] = 0;
    return result;
}
#endif
