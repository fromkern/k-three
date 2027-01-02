/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * arch/k3/include/asm/barrier.h
 *
 * Memory barrier and synchronization primitives for K-Three Linux.
 */

#ifndef _ASM_K3_BARRIER_H
#define _ASM_K3_BARRIER_H

/*
 * The K-Three architecture is strongly ordered: instruction fetch and
 * memory loads/stores execute sequentially in program order with no
 * out-of-order execution or write buffers.
 * Compiler barriers prevent compiler instruction reordering.
 */
#ifndef barrier
#define barrier() __builtin_k3_compiler_barrier()
#endif

#define mb()                    barrier()
#define rmb()                   barrier()
#define wmb()                   barrier()

#define smp_mb()                barrier()
#define smp_rmb()               barrier()
#define smp_wmb()               barrier()

#if defined(__K3_NATIVE_T27__) && !defined(__ASSEMBLY__)
#include <asm/rwonce.h>
#define smp_store_mb(var, value) do { WRITE_ONCE(var, value); smp_mb(); } while (0)
#define smp_mb__before_atomic() smp_mb()
#define smp_mb__after_atomic() smp_mb()
#define smp_acquire__after_ctrl_dep() smp_rmb()

/* Capture operands before publication. Each shared access must fit one
 * native cell. The VM executes LOAD and STORE in program order. */
#define smp_store_release(p, v) do {                     \
        __typeof__(&(p)[0]) __k3_dst = (p);             \
        __typeof__(*(p)) __k3_val = (v);                \
        barrier();                                       \
        WRITE_ONCE(*__k3_dst, __k3_val);                 \
} while (0)
#define smp_load_acquire(p) ({                           \
        __typeof__(*(p)) __k3_val = READ_ONCE(*(p));    \
        barrier();                                       \
        (__typeof__(*(p)))__k3_val;                      \
})
#endif

#endif /* _ASM_K3_BARRIER_H */
