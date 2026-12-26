; SPDX-License-Identifier: EUPL-1.2
#include <generated/asm-offsets.h>
.section .text
; k3_swap_context(outgoing, incoming, last)
; T27 callers spill r6 and r3 before the call. The incoming stack therefore
; owns both the caller's frame pointer and its return link. The live r6 is
; the continuation immediately after this particular call.
.global fn_k3_swap_context
fn_k3_swap_context:
    mov r4, r0
    addi r4, #THREAD_KSP
    store r7, [r4]
    mov r4, r0
    addi r4, #THREAD_KRSP
    store r6, [r4]
    addi r0, #THREAD_PC
    store r6, [r0]
    mov r0, r2
    mov r4, r1
    addi r4, #THREAD_PC
    load r5, [r4]
    mov r4, r1
    addi r4, #THREAD_KRSP
    load r6, [r4]
    addi r1, #THREAD_KSP
    load r7, [r1]
    jmp r5

.global fn_k3_bad_thread_return
fn_k3_bad_thread_return:
    trap #-1
    jmp fn_k3_bad_thread_return
