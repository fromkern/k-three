/* SPDX-License-Identifier: GPL-2.0-only */
#include <asm/k3_linux_atomic.h>
#include <asm/irqflags.h>
#include <asm/barrier.h>
#include <k3/atomic.h>
int k3_atomic_read(const atomic_t *v){return *(const volatile int *)&v->counter;}
void k3_atomic_set(atomic_t *v,int value){*(volatile int *)&v->counter=value;}
static int update(atomic_t *v,int a,int b,int operation)
{
    unsigned long state=arch_local_irq_save();
    int old=k3_atomic_read(v),result=old;
    if(operation==0 || operation==1){
        if(!k3t_atomic_cmpxchg(&v->counter,operation==0 ? old : a,b,&result))__builtin_trap();
    }else{
        if(!k3t_atomic_add(a,&v->counter,&result))__builtin_trap();
        if(operation==3)result=old;
    }
    arch_local_irq_restore(state);return result;
}
int k3_atomic_add_return(int n,atomic_t *v){return update(v,n,0,2);}
int k3_atomic_fetch_add(int n,atomic_t *v){return update(v,n,0,3);}
int k3_atomic_sub_return(int n,atomic_t *v){return k3_atomic_add_return(-n,v);}
int k3_atomic_fetch_sub(int n,atomic_t *v){return k3_atomic_fetch_add(-n,v);}
void k3_atomic_add(int n,atomic_t *v){k3_atomic_add_return(n,v);}
void k3_atomic_sub(int n,atomic_t *v){k3_atomic_sub_return(n,v);}
void k3_atomic_inc(atomic_t *v){k3_atomic_add(1,v);}
void k3_atomic_dec(atomic_t *v){k3_atomic_sub(1,v);}
int k3_atomic_inc_return(atomic_t *v){return k3_atomic_add_return(1,v);}
int k3_atomic_dec_return(atomic_t *v){return k3_atomic_sub_return(1,v);}
int k3_atomic_xchg(atomic_t *v,int value){return update(v,0,value,0);}
int k3_atomic_cmpxchg(atomic_t *v,int old,int value){return update(v,old,value,1);}
_Bool k3_atomic_try_cmpxchg(atomic_t *v,int *expected,int desired){int old=*expected;int seen=k3_atomic_cmpxchg(v,old,desired);if(seen==old)return 1;*expected=seen;return 0;}
_Bool k3_atomic_add_unless(atomic_t *v,int delta,int unless){unsigned long flags=arch_local_irq_save();int old=k3_atomic_read(v);if(old!=unless)k3_atomic_add(delta,v);arch_local_irq_restore(flags);return old!=unless;}
_Bool k3_atomic_inc_not_zero(atomic_t *v){return k3_atomic_add_unless(v,1,0);}
_Bool k3_atomic_dec_and_test(atomic_t *v){return k3_atomic_dec_return(v)==0;}
_Bool k3_atomic_inc_and_test(atomic_t *v){return k3_atomic_inc_return(v)==0;}
_Bool k3_atomic_sub_and_test(int n,atomic_t *v){return k3_atomic_sub_return(n,v)==0;}
_Bool k3_atomic_add_negative(int n,atomic_t *v){return k3_atomic_add_return(n,v)<0;}
long k3_atomic_long_read(const atomic_long_t *v){return k3_atomic_read(v);}
void k3_atomic_long_set(atomic_long_t *v,long value){k3_atomic_set(v,value);}
void k3_atomic_long_add(long value,atomic_long_t *v){k3_atomic_add(value,v);}
void k3_atomic_long_sub(long value,atomic_long_t *v){k3_atomic_sub(value,v);}
void k3_atomic_long_inc(atomic_long_t *v){k3_atomic_inc(v);}
void k3_atomic_long_dec(atomic_long_t *v){k3_atomic_dec(v);}
long k3_atomic_long_add_return(long value,atomic_long_t *v){return k3_atomic_add_return(value,v);}
long k3_atomic_long_sub_return(long value,atomic_long_t *v){return k3_atomic_sub_return(value,v);}
long k3_atomic_long_fetch_add(long value,atomic_long_t *v){return k3_atomic_fetch_add(value,v);}
long k3_atomic_long_fetch_sub(long value,atomic_long_t *v){return k3_atomic_fetch_sub(value,v);}
long k3_atomic_long_inc_return(atomic_long_t *v){return k3_atomic_inc_return(v);}
long k3_atomic_long_dec_return(atomic_long_t *v){return k3_atomic_dec_return(v);}
long k3_atomic_long_xchg(atomic_long_t *v,long value){return k3_atomic_xchg(v,value);}
long k3_atomic_long_cmpxchg(atomic_long_t *v,long old,long value){return k3_atomic_cmpxchg(v,old,value);}
_Bool k3_atomic_long_try_cmpxchg(atomic_long_t *v,long *old,long value){return k3_atomic_try_cmpxchg(v,(int *)old,value);}
_Bool k3_atomic_long_add_unless(atomic_long_t *v,long delta,long unless){return k3_atomic_add_unless(v,delta,unless);}
_Bool k3_atomic_long_inc_not_zero(atomic_long_t *v){return k3_atomic_inc_not_zero(v);}
_Bool k3_atomic_long_dec_and_test(atomic_long_t *v){return k3_atomic_dec_and_test(v);}
_Bool k3_atomic_long_inc_and_test(atomic_long_t *v){return k3_atomic_inc_and_test(v);}
_Bool k3_atomic_long_sub_and_test(long value,atomic_long_t *v){return k3_atomic_sub_and_test(value,v);}
_Bool k3_atomic_long_add_negative(long value,atomic_long_t *v){return k3_atomic_add_negative(value,v);}

long k3_atomic_long_dec_if_positive(atomic_long_t *v)
{
    long old = atomic_long_read(v);
    while (old > 0) {
        long next = old - 1;
        if (atomic_long_try_cmpxchg(v, &old, next))
            return next;
    }
    /* Linux returns the prospective value even when no store occurs. */
    return old - 1;
}
