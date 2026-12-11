/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_ATOMIC_H
#define K3_NATIVE_ATOMIC_H
#include <k3/control.h>
/* Local single-executor primitives, NOT SMP/C11 atomics or memory barriers.
 * Initialized/backed, stable mapped RAM and supervisor control are required.
 * irq_save returns previous 0/1, -1 on rejection; restore returns success.
 * Operations return 1 valid, 0 rejected; outputs preserve on rejection. Output
 * and target must be nonnull, writable and physically distinct words. */
k3_word k3t_local_irq_save(void);
k3_word k3t_local_irq_restore(k3_word saved);
k3_word k3t_atomic_exchange(k3_word *target,k3_word value,k3_word *old);
/* Returns observed old value; swap occurs iff old==expected. */
k3_word k3t_atomic_cmpxchg(k3_word *target,k3_word expected,k3_word desired,k3_word *old);
/* Native balanced-word wrap modulo 3^27, returns the new value. */
k3_word k3t_atomic_add(k3_word delta,k3_word *target,k3_word *result);
#endif
