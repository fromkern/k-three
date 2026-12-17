/*
 * arch/k3/include/asm/processor.h
 *
 * Processor architecture definitions, thread structures, and privilege states.
 */

#ifndef _ASM_K3_PROCESSOR_H
#define _ASM_K3_PROCESSOR_H

#include "ptrace.h"

#ifdef __K3_NATIVE_T27__
/* One ordered instruction, allowing the VM to deliver pending IRQs. */
#define cpu_relax() __builtin_k3_compiler_barrier()
#endif

#define K3_CPU_NAME         "K-Three Balanced Ternary"
#define K3_CPU_TRITS        27
#define K3_CPU_REG_COUNT    8

/* Hardware privilege levels */
#define K3_MODE_KERNEL      0
#define K3_MODE_USER        1
#ifdef __K3_NATIVE_T27__
#define INIT_THREAD { .mode = K3_MODE_KERNEL }
#endif

/* Architecture thread context saved during switch_to() */
struct thread_struct {
    unsigned long ksp;            /* Kernel stack pointer (r7) */
    unsigned long krsp;           /* Saved link register (r6); historical member name */
    unsigned long pc;            /* Program counter */
    int      mode;          /* Execution mode */
    struct pt_regs *regs;   /* Pointer to user registers on kernel stack */
#ifdef __K3_NATIVE_T27__
    unsigned long wait_frame; /* r3 at the context-switch call site */
#endif
};

#endif /* _ASM_K3_PROCESSOR_H */
