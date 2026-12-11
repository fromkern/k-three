/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_PREEMPT_H
#define K3_NATIVE_PREEMPT_H
#if defined(CONFIG_SMP) || defined(CONFIG_PREEMPTION) || defined(CONFIG_PREEMPT_RT) || defined(CONFIG_PREEMPT_NOTIFIERS)
#error Native reference preemption supports one executor and nonpreemptive scheduling only
#endif
#include <asm/thread_info.h>
#define PREEMPT_OFFSET 1
#define SOFTIRQ_OFFSET 6561
#define HARDIRQ_OFFSET 43046721
#define NMI_OFFSET 3486784401
#define SOFTIRQ_DISABLE_OFFSET (2*SOFTIRQ_OFFSET)
#define PREEMPT_ENABLED 0
#define INIT_PREEMPT_COUNT 1
#ifdef CONFIG_PREEMPT_COUNT
#define PREEMPT_DISABLE_OFFSET 1
#else
#define PREEMPT_DISABLE_OFFSET 0
#endif
#define PREEMPT_DISABLED PREEMPT_DISABLE_OFFSET
#define FORK_PREEMPT_COUNT (2*PREEMPT_DISABLE_OFFSET)
#define PREEMPT_LOCK_OFFSET PREEMPT_DISABLE_OFFSET
#define SOFTIRQ_LOCK_OFFSET (SOFTIRQ_DISABLE_OFFSET+PREEMPT_LOCK_OFFSET)
/* Numeric radix fields: 8+8+4+4 trits, not binary bit masks. Reschedule state
 * lives in thread flags, leaving the full signed word/address ABI unchanged. */
void k3_preempt_bind(struct thread_info *info);
struct thread_info *current_thread_info(void);
int preempt_count(void);
volatile int *preempt_count_ptr(void);
void preempt_count_set(int count);
void __preempt_count_add(int value);
void __preempt_count_sub(int value);
_Bool __preempt_count_dec_and_test(void);
int hardirq_count(void);
int softirq_count(void);
int nmi_count(void);
int irq_count(void);
int in_serving_softirq(void);
int interrupt_context_level(void);
_Bool in_task(void);
_Bool in_atomic(void);
_Bool in_atomic_preempt_off(void);
void set_preempt_need_resched(void);
void clear_preempt_need_resched(void);
_Bool test_preempt_need_resched(void);
_Bool should_resched(int offset);
void preempt_disable(void);
void preempt_enable(void);
_Bool k3_preemptible(void);
#define preempt_count_add __preempt_count_add
#define preempt_count_sub __preempt_count_sub
#define preempt_count_dec_and_test __preempt_count_dec_and_test
#define __preempt_count_inc() __preempt_count_add(1)
#define __preempt_count_dec() __preempt_count_sub(1)
#define preempt_count_inc() __preempt_count_add(1)
#define preempt_count_dec() __preempt_count_sub(1)
#define preempt_enable_no_resched preempt_enable
#define sched_preempt_enable_no_resched preempt_enable
#define preempt_disable_notrace preempt_disable
#define preempt_enable_notrace preempt_enable
#define preempt_enable_no_resched_notrace preempt_enable
#define preemptible() k3_preemptible()
#define in_nmi() nmi_count()
#define in_hardirq() hardirq_count()
#define in_irq() hardirq_count()
#define in_softirq() softirq_count()
#define in_interrupt() irq_count()
#define init_task_preempt_count(p) do { task_thread_info(p)->preempt_count=FORK_PREEMPT_COUNT; } while(0)
#define init_idle_preempt_count(p,cpu) do { task_thread_info(p)->preempt_count=PREEMPT_DISABLED; } while(0)
#endif
