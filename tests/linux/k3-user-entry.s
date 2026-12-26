; SPDX-License-Identifier: EUPL-1.2
; Exercise the production Linux entry.o with an observer in place of the
; syscall handler. User ASID 7 has only RX code and a high RW stack page.
.include "../../examples/firmware/control.inc"
.global _start
.extern kernel_trap_entry
.extern fn_k3_install_irq
.extern fn_k3_restore_user
.section .text
_start:
    li r7, #2000000
    li r0, kernel_trap_entry
    setvec r0
    li r0, timer
    call fn_k3_install_irq
    li r0, #1999647        ; supervisor stack page containing 2000000-1
    li r1, CTL_VA
    store r0, [r1]
    li r0, #3
    li r1, CTL_FLAGS
    store r0, [r1]
    li r1, CTL
    store r0, [r1]         ; PROTECT

    li r0, user
    clr r1
    li r2, user_end
copy:
    load r3, [r0]
    store r3, [r1]
    addi r0, #1
    addi r1, #1
    cmp r3, r0, r2
    brn r3, copy

    ldi r0, #7
    li r1, CTL_ASID
    store r0, [r1]
    li r1, CTL
    ldi r0, #4
    store r0, [r1]         ; CREATE
    li r0, #43046721
    clr r1
    ldi r2, #13
    call map
    li r0, #-729
    li r1, #729
    ldi r2, #11
    call map
    li r1, CTL_IRQ_ENABLE
    ldi r0, #1
    store r0, [r1]

    li r0, #43046721
    push r0                ; saved PC
    li r0, #-10
    push r0                ; user SP
    ldi r0, #1
    push r0                ; saved mode
    ldi r0, #10
fill:
    push r0
    addi r0, #1
    mov r1, r0
    subi r1, #17
    brnz r1, fill
    mov r0, r7
resume:
    ldi r1, #7
    li r2, observe
    call fn_k3_restore_user
failed:
    ldi r0, #-1
    halt

map:
    li r3, CTL_VA
    store r0, [r3]
    addi r3, #1
    store r1, [r3]
    addi r3, #1
    store r2, [r3]
    li r3, CTL
    ldi r0, #1
    store r0, [r3]
    li r3, CTL_STATUS
    load r0, [r3]
    brnz r0, failed
    ret

observe:
    subi r1, #7
    brnz r1, failed
    mov r1, r0
    subi r1, #1999990
    brnz r1, failed
    li r1, CTL_TRAP_VALID
    load r1, [r1]
    brnz r1, failed
    li r1, CTL_CURRENT_ASID
    load r1, [r1]
    brnz r1, failed
    mov r1, r0
    addi r1, #7
    load r3, [r1]
    subi r3, #1
    brnz r3, failed
    subi r2, #2
    brz r2, fault
    subi r2, #3
    brnz r2, failed
    brnz r4, private_trap

    addi r1, #1
    load r3, [r1]
    addi r3, #11
    brnz r3, failed
    ; The supervisor must be able to take an actual IRQ during dispatch.
    li r1, #6007
    ldi r3, #4
    store r3, [r1]
    li r1, observed
    load r3, [r1]
    subi r3, #1
    brnz r3, failed
    mov r1, r0
    addi r1, #6
    ldi r3, #-123
    store r3, [r1]
    jmp resume
private_trap:
    subi r4, #4
    brnz r4, failed
    jmp resume
fault:
    li r1, CTL_FAULT_ADDR
    load r1, [r1]
    subi r1, #1999990
    brnz r1, failed
    mov r7, r0
    addi r7, #6
    load r0, [r7]
    addi r7, #4
    halt
timer:
    li r1, observed
    ldi r3, #1
    store r3, [r1]
    ret

user:
    push r0
    trap #0
    addi r0, #123
    brnz r0, bad
    pop r0
    subi r0, #10
    brnz r0, bad
    subi r1, #11
    brnz r1, bad
    subi r2, #12
    brnz r2, bad
    subi r3, #13
    brnz r3, bad
    subi r4, #14
    brnz r4, bad
    subi r5, #15
    brnz r5, bad
    subi r6, #16
    brnz r6, bad
    trap #4              ; user code cannot invoke the supervisor return
    ldi r0, #42
    li r1, #1999990
    load r2, [r1]        ; supervisor frame inaccessible in ASID 7
bad:
    trap #99
user_end:
.section .data
observed: .word 0
