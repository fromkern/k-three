/*
 * arch/k3/include/asm/processor.h
 *
 * Processor architecture definitions, thread structures, and privilege states.
 */

#ifndef _ASM_K3_PROCESSOR_H
#define _ASM_K3_PROCESSOR_H

#include "ptrace.h"

#define K3_CPU_NAME         "K-Three Balanced Ternary"
#define K3_CPU_TRITS        27
#define K3_CPU_REG_COUNT    8

/* Hardware privilege levels */
#define K3_MODE_KERNEL      0
#define K3_MODE_USER        1

/* Architecture thread context saved during switch_to() */
struct thread_struct {
    unsigned long ksp;            /* Kernel stack pointer (r7) */
    unsigned long krsp;           /* Saved link register (r6); historical member name */
    unsigned long pc;            /* Program counter */
    int      mode;          /* Execution mode */
    struct pt_regs *regs;   /* Pointer to user registers on kernel stack */
};

#endif /* _ASM_K3_PROCESSOR_H */
