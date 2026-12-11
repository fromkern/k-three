/* SPDX-License-Identifier: GPL-2.0-only */
#include <asm/k3_preempt.h>
#include <asm/hardirq.h>
#include <asm/irqflags.h>
#include <asm/bitops.h>
#include <asm/barrier.h>
#include <k3/control.h>
#define COUNTER_LIMIT 282429536481
static struct thread_info bootstrap={.preempt_count=INIT_PREEMPT_COUNT};
static struct thread_info *active=&bootstrap;
irq_cpustat_t irq_stat;
static void valid(int value) { if(value<0 || value>=COUNTER_LIMIT) __builtin_trap(); }
struct thread_info *current_thread_info(void) { return active; }
void k3_preempt_bind(struct thread_info *info)
{
    if(!info || info->cpu!=0) __builtin_trap(); valid(info->preempt_count);
    unsigned long flags=arch_local_irq_save(); active=info; arch_local_irq_restore(flags);
}
int preempt_count(void) { int value=active->preempt_count; valid(value); return value; }
volatile int *preempt_count_ptr(void) { return &active->preempt_count; }
void preempt_count_set(int value)
{
    valid(value); unsigned long flags=arch_local_irq_save(); active->preempt_count=value; arch_local_irq_restore(flags);
}
static void adjust(int amount,int subtract)
{
    if(amount<0) { amount=-amount; subtract=!subtract; } valid(amount);
    unsigned long flags=arch_local_irq_save(); int value=preempt_count();
    int weights[4]={1,6561,43046721,3486784401}; int bases[4]={6561,6561,81,81};
    int i=0;
    while(i<4) {
        int old=(value/weights[i])%bases[i],delta=(amount/weights[i])%bases[i];
        int next=subtract ? old-delta : old+delta;
        if(next<0 || next>=bases[i]) __builtin_trap(); i++;
    }
    active->preempt_count=subtract ? value-amount : value+amount;
    arch_local_irq_restore(flags);
}
void __preempt_count_add(int value) { adjust(value,0); }
void __preempt_count_sub(int value) { adjust(value,1); }
int hardirq_count(void) { return (preempt_count()/HARDIRQ_OFFSET)%81*HARDIRQ_OFFSET; }
int softirq_count(void) { return (preempt_count()/SOFTIRQ_OFFSET)%6561*SOFTIRQ_OFFSET; }
int nmi_count(void) { return preempt_count()/NMI_OFFSET*NMI_OFFSET; }
int irq_count(void) { int value=preempt_count(); return value-value%6561; }
int in_serving_softirq(void) { return ((preempt_count()/SOFTIRQ_OFFSET)%6561)%2; }
int interrupt_context_level(void)
{
    if(nmi_count()) return 3; if(hardirq_count()) return 2; if(in_serving_softirq()) return 1; return 0;
}
_Bool in_task(void) { return interrupt_context_level()==0; }
_Bool in_atomic(void) { return preempt_count()!=0; }
_Bool in_atomic_preempt_off(void) { return preempt_count()!=PREEMPT_DISABLE_OFFSET; }
void set_preempt_need_resched(void) { set_bit(TIF_NEED_RESCHED,&active->flags); }
void clear_preempt_need_resched(void) { clear_bit(TIF_NEED_RESCHED,&active->flags); }
_Bool test_preempt_need_resched(void) { return test_bit(TIF_NEED_RESCHED,&active->flags); }
_Bool should_resched(int offset) { return preempt_count()==offset && test_preempt_need_resched(); }
_Bool __preempt_count_dec_and_test(void) { __preempt_count_sub(1); return should_resched(0); }
void preempt_disable(void) { barrier(); __preempt_count_add(PREEMPT_DISABLE_OFFSET); }
void preempt_enable(void) { __preempt_count_sub(PREEMPT_DISABLE_OFFSET); barrier(); }
_Bool k3_preemptible(void)
{
#ifdef CONFIG_PREEMPT_COUNT
    return preempt_count()==0 && !arch_irqs_disabled();
#else
    return 0;
#endif
}
void ack_bad_irq(unsigned int irq) { (void)irq; __builtin_trap(); }
unsigned int k3_irq_decode_pending(unsigned int mask)
{
    if(mask>255) __builtin_trap(); int raw=mask;
    int result=0,place=1,index=0;
    /* Device protocol uses a binary mask. Decode explicitly to native flags. */
    while(index<8) { if(raw%2) result+=place; raw/=2; place*=3; index++; }
    return result;
}

unsigned int k3_irq_pending(void) { int raw=k3t_read(30);if(raw<0) __builtin_trap();return k3_irq_decode_pending(raw); }
