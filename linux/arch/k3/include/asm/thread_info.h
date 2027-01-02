/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * arch/k3/include/asm/thread_info.h
 *
 * Low-level thread information and scheduler flags for K-Three Linux.
 */

#ifndef _ASM_K3_THREAD_INFO_H
#define _ASM_K3_THREAD_INFO_H


#ifdef __K3_NATIVE_T27__
#include <asm/page.h>
/* Ternary buddy order two gives nine contiguous 729-word pages.
 * THREAD_SIZE is the stack allocation, separate from saved registers. */
#define THREAD_SIZE_ORDER 2
#define THREAD_SIZE (9UL * K3_PAGE_SIZE)
#define INIT_THREAD_INFO(tsk) { .task = &(tsk), .flags = 0, \
                                .preempt_count = INIT_PREEMPT_COUNT, .cpu = 0 }
#endif

struct task_struct;

struct thread_info {
    struct task_struct *task;       /* Main task structure */
    unsigned long       flags;      /* Low-level thread flags */
    int                 preempt_count; /* 0 => preemptible, >0 => preemption disabled */
    int                 cpu;        /* Current CPU index */
};

/* Thread Information Flags */
#define TIF_SIGPENDING          0   /* Signal pending for task */
#define TIF_NEED_RESCHED        1   /* Rescheduling required */
#define TIF_NOTIFY_RESUME       2   /* Callback on return to user mode */
#define TIF_MEMDIE              3   /* Process killed by OOM killer */

#ifdef __K3_NATIVE_T27__
#define TIF_NOTIFY_SIGNAL       4
#define TIF_SYSCALL_TRACE       5
#define _TIF_SYSCALL_TRACE      (1UL << TIF_SYSCALL_TRACE)
#define _TIF_NOTIFY_SIGNAL      (1UL << TIF_NOTIFY_SIGNAL)
#endif

#define _TIF_SIGPENDING         (1 << TIF_SIGPENDING)
#define _TIF_NEED_RESCHED       (1 << TIF_NEED_RESCHED)
#define _TIF_NOTIFY_RESUME      (1 << TIF_NOTIFY_RESUME)

/* Generic kernel preemption interfaces must supply real state changes. */

#endif /* _ASM_K3_THREAD_INFO_H */
