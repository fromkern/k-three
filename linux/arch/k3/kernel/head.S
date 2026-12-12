; SPDX-License-Identifier: GPL-2.0-only
; Boot starts in supervisor mode before trap-vector setup. The linker
; reserves the initial stack from the address of init_thread_info.

#include <generated/asm-offsets.h>
.section .text
.global start
.extern g_init_stack
.extern fn_k3_boot_start
start:
    li r7, g_init_stack+K3_STACK_WORDS
    call fn_k3_boot_start
bad_boot_return:
    trap #-1
    jmp bad_boot_return
