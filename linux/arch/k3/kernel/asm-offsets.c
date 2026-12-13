/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/kbuild.h>
#include <asm/ptrace.h>
#include <asm/thread_info.h>
#include <asm/processor.h>
#include <asm/page.h>
int main(void)
{
    DEFINE(PT_R0, __builtin_offsetof(struct pt_regs,r0));
    DEFINE(PT_R1, __builtin_offsetof(struct pt_regs,r1));
    DEFINE(PT_R2, __builtin_offsetof(struct pt_regs,r2));
    DEFINE(PT_R3, __builtin_offsetof(struct pt_regs,r3));
    DEFINE(PT_R4, __builtin_offsetof(struct pt_regs,r4));
    DEFINE(PT_R5, __builtin_offsetof(struct pt_regs,r5));
    DEFINE(PT_R6, __builtin_offsetof(struct pt_regs,r6));
    DEFINE(PT_SIZE, sizeof(struct pt_regs));
    DEFINE(K3_FRAME_MODE, __builtin_offsetof(struct k3_exception_frame,saved_mode));
    DEFINE(K3_FRAME_SIZE, sizeof(struct k3_exception_frame));
    DEFINE(TI_TASK, __builtin_offsetof(struct thread_info,task));
    DEFINE(TI_FLAGS, __builtin_offsetof(struct thread_info,flags));
    DEFINE(TI_PREEMPT_COUNT, __builtin_offsetof(struct thread_info,preempt_count));
    DEFINE(TI_CPU, __builtin_offsetof(struct thread_info,cpu));
    DEFINE(TI_SIZE, sizeof(struct thread_info));
    DEFINE(THREAD_KSP, __builtin_offsetof(struct thread_struct,ksp));
    DEFINE(THREAD_KRSP, __builtin_offsetof(struct thread_struct,krsp));
    DEFINE(THREAD_PC, __builtin_offsetof(struct thread_struct,pc));
    DEFINE(THREAD_MODE, __builtin_offsetof(struct thread_struct,mode));
    DEFINE(THREAD_REGS, __builtin_offsetof(struct thread_struct,regs));
    DEFINE(THREAD_STRUCT_SIZE, sizeof(struct thread_struct));
    DEFINE(K3_STACK_WORDS, THREAD_SIZE);
    DEFINE(K3_STACK_ORDER, THREAD_SIZE_ORDER);
    DEFINE(K3_PAGE_WORDS, K3_PAGE_SIZE);
    return 0;
}
