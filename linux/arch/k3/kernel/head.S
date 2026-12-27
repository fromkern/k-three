; SPDX-License-Identifier: GPL-2.0-only
; Supervisor reset. Publish the vector after setting the initial stack.

#include <generated/asm-offsets.h>
.section .head.text
.global start
.extern kernel_trap_entry
.extern g_init_stack
.extern fn_k3_boot_start
start:
    li r7, g_init_stack+K3_STACK_WORDS
    li r0, kernel_trap_entry
    setvec r0
    call fn_k3_boot_start
bad_boot_return:
    trap #-1
    jmp bad_boot_return
