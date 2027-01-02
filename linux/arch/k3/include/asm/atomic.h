/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * arch/k3/include/asm/atomic.h
 *
 * Ternary atomic operations for K-Three Linux.
 */

#ifndef _ASM_K3_ATOMIC_H
#define _ASM_K3_ATOMIC_H

#ifndef __K3_NATIVE_T27__
/* Historical host simulation only; target preprocessing excludes this file. */
#include "host/atomic.h"
#else

#include <linux/types.h>
#ifdef CONFIG_SMP
#error K3 atomic operations require the single-executor reference model
#endif
/* Native 27-trit counters; wider atomic64 storage/arithmetic is not supplied. */
int k3_atomic_read(const atomic_t *v);
#define arch_atomic_read k3_atomic_read
void k3_atomic_set(atomic_t *v,int value);
#define arch_atomic_set k3_atomic_set
void k3_atomic_add(int value,atomic_t *v);
#define arch_atomic_add k3_atomic_add
void k3_atomic_sub(int value,atomic_t *v);
#define arch_atomic_sub k3_atomic_sub
void k3_atomic_inc(atomic_t *v);
#define arch_atomic_inc k3_atomic_inc
void k3_atomic_dec(atomic_t *v);
#define arch_atomic_dec k3_atomic_dec
int k3_atomic_add_return(int value,atomic_t *v);
#define arch_atomic_add_return k3_atomic_add_return
int k3_atomic_sub_return(int value,atomic_t *v);
#define arch_atomic_sub_return k3_atomic_sub_return
int k3_atomic_fetch_add(int value,atomic_t *v);
#define arch_atomic_fetch_add k3_atomic_fetch_add
int k3_atomic_fetch_sub(int value,atomic_t *v);
#define arch_atomic_fetch_sub k3_atomic_fetch_sub
int k3_atomic_inc_return(atomic_t *v);
#define arch_atomic_inc_return k3_atomic_inc_return
int k3_atomic_dec_return(atomic_t *v);
#define arch_atomic_dec_return k3_atomic_dec_return
int k3_atomic_xchg(atomic_t *v,int value);
#define arch_atomic_xchg k3_atomic_xchg
int k3_atomic_cmpxchg(atomic_t *v,int old,int value);
#define arch_atomic_cmpxchg k3_atomic_cmpxchg
_Bool k3_atomic_try_cmpxchg(atomic_t *v,int *old,int value);
#define arch_atomic_try_cmpxchg k3_atomic_try_cmpxchg
_Bool k3_atomic_add_unless(atomic_t *v,int delta,int unless);
#define arch_atomic_add_unless k3_atomic_add_unless
_Bool k3_atomic_inc_not_zero(atomic_t *v);
#define arch_atomic_inc_not_zero k3_atomic_inc_not_zero
_Bool k3_atomic_dec_and_test(atomic_t *v);
#define arch_atomic_dec_and_test k3_atomic_dec_and_test
_Bool k3_atomic_inc_and_test(atomic_t *v);
#define arch_atomic_inc_and_test k3_atomic_inc_and_test
_Bool k3_atomic_sub_and_test(int value,atomic_t *v);
#define arch_atomic_sub_and_test k3_atomic_sub_and_test
_Bool k3_atomic_add_negative(int value,atomic_t *v);
#define arch_atomic_add_negative k3_atomic_add_negative
#endif /* native T27 / host reference */
#endif /* _ASM_K3_ATOMIC_H */
