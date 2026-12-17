/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_LINUX_ATOMIC_H
#define K3_LINUX_ATOMIC_H
#include <asm/atomic.h>
#include <asm/barrier.h>
#include <asm/k3_cmpxchg.h>
/* Strong ordering is retained even for acquire/release/relaxed aliases on UP. */
typedef atomic_t atomic_long_t;
#define raw_atomic_read k3_atomic_read
#define atomic_read k3_atomic_read
#define atomic_read_relaxed k3_atomic_read
#define atomic_read_acquire k3_atomic_read
#define atomic_read_release k3_atomic_read
long k3_atomic_long_read(const atomic_long_t *v);
#define atomic_long_read k3_atomic_long_read
#define atomic_long_read_relaxed k3_atomic_long_read
#define atomic_long_read_acquire k3_atomic_long_read
#define atomic_long_read_release k3_atomic_long_read
#define atomic_set k3_atomic_set
#define atomic_set_relaxed k3_atomic_set
#define atomic_set_acquire k3_atomic_set
#define atomic_set_release k3_atomic_set
void k3_atomic_long_set(atomic_long_t *v,long value);
#define atomic_long_set k3_atomic_long_set
#define atomic_long_set_relaxed k3_atomic_long_set
#define atomic_long_set_acquire k3_atomic_long_set
#define atomic_long_set_release k3_atomic_long_set
#define atomic_add k3_atomic_add
#define atomic_add_relaxed k3_atomic_add
#define atomic_add_acquire k3_atomic_add
#define atomic_add_release k3_atomic_add
void k3_atomic_long_add(long value,atomic_long_t *v);
#define atomic_long_add k3_atomic_long_add
#define atomic_long_add_relaxed k3_atomic_long_add
#define atomic_long_add_acquire k3_atomic_long_add
#define atomic_long_add_release k3_atomic_long_add
#define atomic_sub k3_atomic_sub
#define atomic_sub_relaxed k3_atomic_sub
#define atomic_sub_acquire k3_atomic_sub
#define atomic_sub_release k3_atomic_sub
void k3_atomic_long_sub(long value,atomic_long_t *v);
#define atomic_long_sub k3_atomic_long_sub
#define atomic_long_sub_relaxed k3_atomic_long_sub
#define atomic_long_sub_acquire k3_atomic_long_sub
#define atomic_long_sub_release k3_atomic_long_sub
#define atomic_inc k3_atomic_inc
#define atomic_inc_relaxed k3_atomic_inc
#define atomic_inc_acquire k3_atomic_inc
#define atomic_inc_release k3_atomic_inc
void k3_atomic_long_inc(atomic_long_t *v);
#define atomic_long_inc k3_atomic_long_inc
#define atomic_long_inc_relaxed k3_atomic_long_inc
#define atomic_long_inc_acquire k3_atomic_long_inc
#define atomic_long_inc_release k3_atomic_long_inc
#define atomic_dec k3_atomic_dec
#define atomic_dec_relaxed k3_atomic_dec
#define atomic_dec_acquire k3_atomic_dec
#define atomic_dec_release k3_atomic_dec
void k3_atomic_long_dec(atomic_long_t *v);
#define atomic_long_dec k3_atomic_long_dec
#define atomic_long_dec_relaxed k3_atomic_long_dec
#define atomic_long_dec_acquire k3_atomic_long_dec
#define atomic_long_dec_release k3_atomic_long_dec
#define atomic_add_return k3_atomic_add_return
#define atomic_add_return_relaxed k3_atomic_add_return
#define atomic_add_return_acquire k3_atomic_add_return
#define atomic_add_return_release k3_atomic_add_return
long k3_atomic_long_add_return(long value,atomic_long_t *v);
#define atomic_long_add_return k3_atomic_long_add_return
#define atomic_long_add_return_relaxed k3_atomic_long_add_return
#define atomic_long_add_return_acquire k3_atomic_long_add_return
#define atomic_long_add_return_release k3_atomic_long_add_return
#define atomic_sub_return k3_atomic_sub_return
#define atomic_sub_return_relaxed k3_atomic_sub_return
#define atomic_sub_return_acquire k3_atomic_sub_return
#define atomic_sub_return_release k3_atomic_sub_return
long k3_atomic_long_sub_return(long value,atomic_long_t *v);
#define atomic_long_sub_return k3_atomic_long_sub_return
#define atomic_long_sub_return_relaxed k3_atomic_long_sub_return
#define atomic_long_sub_return_acquire k3_atomic_long_sub_return
#define atomic_long_sub_return_release k3_atomic_long_sub_return
#define atomic_fetch_add k3_atomic_fetch_add
#define atomic_fetch_add_relaxed k3_atomic_fetch_add
#define atomic_fetch_add_acquire k3_atomic_fetch_add
#define atomic_fetch_add_release k3_atomic_fetch_add
long k3_atomic_long_fetch_add(long value,atomic_long_t *v);
#define atomic_long_fetch_add k3_atomic_long_fetch_add
#define atomic_long_fetch_add_relaxed k3_atomic_long_fetch_add
#define atomic_long_fetch_add_acquire k3_atomic_long_fetch_add
#define atomic_long_fetch_add_release k3_atomic_long_fetch_add
#define atomic_fetch_sub k3_atomic_fetch_sub
#define atomic_fetch_sub_relaxed k3_atomic_fetch_sub
#define atomic_fetch_sub_acquire k3_atomic_fetch_sub
#define atomic_fetch_sub_release k3_atomic_fetch_sub
long k3_atomic_long_fetch_sub(long value,atomic_long_t *v);
#define atomic_long_fetch_sub k3_atomic_long_fetch_sub
#define atomic_long_fetch_sub_relaxed k3_atomic_long_fetch_sub
#define atomic_long_fetch_sub_acquire k3_atomic_long_fetch_sub
#define atomic_long_fetch_sub_release k3_atomic_long_fetch_sub
#define atomic_inc_return k3_atomic_inc_return
#define atomic_inc_return_relaxed k3_atomic_inc_return
#define atomic_inc_return_acquire k3_atomic_inc_return
#define atomic_inc_return_release k3_atomic_inc_return
long k3_atomic_long_inc_return(atomic_long_t *v);
#define atomic_long_inc_return k3_atomic_long_inc_return
#define atomic_long_inc_return_relaxed k3_atomic_long_inc_return
#define atomic_long_inc_return_acquire k3_atomic_long_inc_return
#define atomic_long_inc_return_release k3_atomic_long_inc_return
#define atomic_dec_return k3_atomic_dec_return
#define atomic_dec_return_relaxed k3_atomic_dec_return
#define atomic_dec_return_acquire k3_atomic_dec_return
#define atomic_dec_return_release k3_atomic_dec_return
long k3_atomic_long_dec_return(atomic_long_t *v);
#define atomic_long_dec_return k3_atomic_long_dec_return
long k3_atomic_long_dec_if_positive(atomic_long_t *v);
#define atomic_long_dec_if_positive k3_atomic_long_dec_if_positive
#define atomic_long_dec_return_relaxed k3_atomic_long_dec_return
#define atomic_long_dec_return_acquire k3_atomic_long_dec_return
#define atomic_long_dec_return_release k3_atomic_long_dec_return
#define atomic_xchg k3_atomic_xchg
#define atomic_xchg_relaxed k3_atomic_xchg
#define atomic_xchg_acquire k3_atomic_xchg
#define atomic_xchg_release k3_atomic_xchg
long k3_atomic_long_xchg(atomic_long_t *v,long value);
#define atomic_long_xchg k3_atomic_long_xchg
#define atomic_long_xchg_relaxed k3_atomic_long_xchg
#define atomic_long_xchg_acquire k3_atomic_long_xchg
#define atomic_long_xchg_release k3_atomic_long_xchg
#define atomic_cmpxchg k3_atomic_cmpxchg
#define atomic_cmpxchg_relaxed k3_atomic_cmpxchg
#define atomic_cmpxchg_acquire k3_atomic_cmpxchg
#define atomic_cmpxchg_release k3_atomic_cmpxchg
long k3_atomic_long_cmpxchg(atomic_long_t *v,long old,long value);
#define atomic_long_cmpxchg k3_atomic_long_cmpxchg
#define atomic_long_cmpxchg_relaxed k3_atomic_long_cmpxchg
#define atomic_long_cmpxchg_acquire k3_atomic_long_cmpxchg
#define atomic_long_cmpxchg_release k3_atomic_long_cmpxchg
#define atomic_try_cmpxchg k3_atomic_try_cmpxchg
#define atomic_try_cmpxchg_relaxed k3_atomic_try_cmpxchg
#define atomic_try_cmpxchg_acquire k3_atomic_try_cmpxchg
#define atomic_try_cmpxchg_release k3_atomic_try_cmpxchg
_Bool k3_atomic_long_try_cmpxchg(atomic_long_t *v,long *old,long value);
#define atomic_long_try_cmpxchg k3_atomic_long_try_cmpxchg
#define atomic_long_try_cmpxchg_relaxed k3_atomic_long_try_cmpxchg
#define atomic_long_try_cmpxchg_acquire k3_atomic_long_try_cmpxchg
#define atomic_long_try_cmpxchg_release k3_atomic_long_try_cmpxchg
#define atomic_add_unless k3_atomic_add_unless
#define atomic_add_unless_relaxed k3_atomic_add_unless
#define atomic_add_unless_acquire k3_atomic_add_unless
#define atomic_add_unless_release k3_atomic_add_unless
_Bool k3_atomic_long_add_unless(atomic_long_t *v,long delta,long unless);
#define atomic_long_add_unless k3_atomic_long_add_unless
#define atomic_long_add_unless_relaxed k3_atomic_long_add_unless
#define atomic_long_add_unless_acquire k3_atomic_long_add_unless
#define atomic_long_add_unless_release k3_atomic_long_add_unless
#define atomic_inc_not_zero k3_atomic_inc_not_zero
#define atomic_inc_not_zero_relaxed k3_atomic_inc_not_zero
#define atomic_inc_not_zero_acquire k3_atomic_inc_not_zero
#define atomic_inc_not_zero_release k3_atomic_inc_not_zero
_Bool k3_atomic_long_inc_not_zero(atomic_long_t *v);
#define atomic_long_inc_not_zero k3_atomic_long_inc_not_zero
#define atomic_long_inc_not_zero_relaxed k3_atomic_long_inc_not_zero
#define atomic_long_inc_not_zero_acquire k3_atomic_long_inc_not_zero
#define atomic_long_inc_not_zero_release k3_atomic_long_inc_not_zero
#define atomic_dec_and_test k3_atomic_dec_and_test
#define atomic_dec_and_test_relaxed k3_atomic_dec_and_test
#define atomic_dec_and_test_acquire k3_atomic_dec_and_test
#define atomic_dec_and_test_release k3_atomic_dec_and_test
_Bool k3_atomic_long_dec_and_test(atomic_long_t *v);
#define atomic_long_dec_and_test k3_atomic_long_dec_and_test
#define atomic_long_dec_and_test_relaxed k3_atomic_long_dec_and_test
#define atomic_long_dec_and_test_acquire k3_atomic_long_dec_and_test
#define atomic_long_dec_and_test_release k3_atomic_long_dec_and_test
#define atomic_inc_and_test k3_atomic_inc_and_test
#define atomic_inc_and_test_relaxed k3_atomic_inc_and_test
#define atomic_inc_and_test_acquire k3_atomic_inc_and_test
#define atomic_inc_and_test_release k3_atomic_inc_and_test
_Bool k3_atomic_long_inc_and_test(atomic_long_t *v);
#define atomic_long_inc_and_test k3_atomic_long_inc_and_test
#define atomic_long_inc_and_test_relaxed k3_atomic_long_inc_and_test
#define atomic_long_inc_and_test_acquire k3_atomic_long_inc_and_test
#define atomic_long_inc_and_test_release k3_atomic_long_inc_and_test
#define atomic_sub_and_test k3_atomic_sub_and_test
#define atomic_sub_and_test_relaxed k3_atomic_sub_and_test
#define atomic_sub_and_test_acquire k3_atomic_sub_and_test
#define atomic_sub_and_test_release k3_atomic_sub_and_test
_Bool k3_atomic_long_sub_and_test(long value,atomic_long_t *v);
#define atomic_long_sub_and_test k3_atomic_long_sub_and_test
#define atomic_long_sub_and_test_relaxed k3_atomic_long_sub_and_test
#define atomic_long_sub_and_test_acquire k3_atomic_long_sub_and_test
#define atomic_long_sub_and_test_release k3_atomic_long_sub_and_test
#define atomic_add_negative k3_atomic_add_negative
#define atomic_add_negative_relaxed k3_atomic_add_negative
#define atomic_add_negative_acquire k3_atomic_add_negative
#define atomic_add_negative_release k3_atomic_add_negative
_Bool k3_atomic_long_add_negative(long value,atomic_long_t *v);
#define atomic_long_add_negative k3_atomic_long_add_negative
#define atomic_long_add_negative_relaxed k3_atomic_long_add_negative
#define atomic_long_add_negative_acquire k3_atomic_long_add_negative
#define atomic_long_add_negative_release k3_atomic_long_add_negative

/* Recheck the sign after interference. Compute the next value in the
 * unsigned residue domain so both signed endpoints wrap on T27. */
static inline _Bool atomic_inc_unless_negative(atomic_t *v)
{
    int old = atomic_read(v);
    while (old >= 0) {
        int next = (int)((unsigned int)old + 1U);
        if (atomic_try_cmpxchg(v, &old, next))
            return 1;
    }
    return 0;
}

static inline _Bool atomic_dec_unless_positive(atomic_t *v)
{
    int old = atomic_read(v);
    while (old <= 0) {
        int next = (int)((unsigned int)old - 1U);
        if (atomic_try_cmpxchg(v, &old, next))
            return 1;
    }
    return 0;
}
#endif
