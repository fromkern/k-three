/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_CMPXCHG_H
#define K3_NATIVE_CMPXCHG_H
#include <asm/irqflags.h>
#ifdef CONFIG_SMP
#error Native IRQ-serialized exchange requires a separate SMP implementation
#endif
/* One native word, including full-namespace pointers. IRQ serialization is
 * sufficient on the current UP target, not NMI-safe. All operand expressions
 * are evaluated once. Expected is updated only on failed comparison. */
#define xchg(ptr, desired) ({ \
    __typeof__(*(ptr)) volatile *__k3_xp = (ptr); \
    _Static_assert(sizeof(*__k3_xp) == 1, "exchange requires one native scalar word"); \
    __typeof__(*__k3_xp) __k3_xnew = (desired); \
    unsigned long __k3_xirq = arch_local_irq_save(); \
    __typeof__(*__k3_xp) __k3_xold = *__k3_xp; \
    *__k3_xp = __k3_xnew; \
    arch_local_irq_restore(__k3_xirq); \
    __k3_xold; \
})
#define try_cmpxchg(ptr, expected, desired) ({ \
    __typeof__(*(ptr)) volatile *__k3_cp = (ptr); \
    __typeof__(expected) __k3_ep = (expected); \
    _Static_assert(sizeof(*__k3_cp) == 1, "comparison requires one native scalar word"); \
    _Static_assert(__builtin_types_compatible_p(__typeof__(*__k3_cp), __typeof__(*__k3_ep)), "expected type must match comparison object"); \
    __typeof__(*__k3_cp) __k3_cnew = (desired); \
    unsigned long __k3_cirq = arch_local_irq_save(); \
    __typeof__(*__k3_cp) __k3_cold = *__k3_cp; \
    _Bool __k3_equal = __k3_cold == *__k3_ep; \
    if (__k3_equal) *__k3_cp = __k3_cnew; \
    else *__k3_ep = __k3_cold; \
    arch_local_irq_restore(__k3_cirq); \
    __k3_equal; \
})
#define cmpxchg_relaxed cmpxchg
/* On UP the IRQ-serialized operation orders both sides of the exchange. */
#define try_cmpxchg_acquire try_cmpxchg
#define try_cmpxchg_release try_cmpxchg
#define cmpxchg(ptr, expected, desired) ({ \
    __typeof__(*(ptr)) __k3_seen = (expected); \
    try_cmpxchg((ptr), &__k3_seen, (desired)); \
    __k3_seen; \
})
#endif
