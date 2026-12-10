; Guest-managed demand paging demonstration, NOT Linux.
; Run with k3vm --control. User LOAD faults; the guest kernel maps a zero page,
; returns to the same LOAD, and verifies subsequent STORE/LOAD through that map.
.include "firmware/control.inc"
.equ USER_PAGE, 59049
.equ DEMAND_VA, 43046721
.equ DEMAND_PA, 387420489
.equ FAULT_COUNT, 1500

_start:
    li r7, #2187
    li r1, CTL_ASID
    ldi r0, #0
    store r0, [r1]
    li r1, #FAULT_COUNT
    store r0, [r1]
    ldi r0, #15
    li r1, #USER_PAGE
    mov r2, r1
    call map_page
    brnz r0, failed
    li r1, user_template
    li r2, #USER_PAGE
    li r3, user_end
copy_user:
    load r0, [r1]
    store r0, [r2]
    addi r1, #1
    addi r2, #1
    cmp r4, r1, r3
    brn r4, copy_user

    ; Protect the trusted stack and kernel text before entering user mode.
    li r1, CTL_VA
    li r0, #1458
    store r0, [r1]
    li r1, CTL_FLAGS
    ldi r0, #3
    store r0, [r1]
    li r1, CTL
    ldi r0, #3
    store r0, [r1]
    li r1, CTL_KERNEL_STACK
    li r0, #2187
    store r0, [r1]
    li r1, CTL_VA
    ldi r0, #0
    store r0, [r1]
    li r1, CTL_FLAGS
    ldi r0, #5
    store r0, [r1]
    li r1, CTL
    ldi r0, #3
    store r0, [r1]
    li r0, kernel_trap
    setvec r0
    li r1, CTL_USER_ENTRY
    li r0, #USER_PAGE
    store r0, [r1]
    li r1, CTL_USER_STACK
    li r0, #5000
    store r0, [r1]
    li r1, CTL
    ldi r0, #7
    store r0, [r1]
failed:
    ldi r0, #-1
    halt

; Inputs r0 flags, r1 VA, r2 PA. Result r0 status; clobbers r4/r5/r6.
map_page:
    li r4, CTL_VA
    store r1, [r4]
    li r4, CTL_PA
    store r2, [r4]
    li r4, CTL_FLAGS
    store r0, [r4]
    li r4, CTL
    ldi r0, #1
    store r0, [r4]
    li r4, CTL_STATUS
    load r0, [r4]
    ret

kernel_trap:
    push r0
    push r1
    push r2
    push r3
    push r4
    push r5
    push r6
    li r1, CTL_TRAP_REASON
    load r0, [r1]
    subi r0, #2
    brz r0, page_fault
    subi r0, #3
    brnz r0, failed
    ; Explicit exit must be code zero, with one recovered page fault and r0=123.
    li r1, CTL_TRAP_CODE
    load r0, [r1]
    brnz r0, failed
    li r1, #FAULT_COUNT
    load r1, [r1]
    mov r0, r1
    subi r0, #1
    brnz r0, failed
    mov r2, r7
    addi r2, #6
    load r0, [r2]
    mov r2, r0
    subi r2, #123
    brnz r2, failed
    halt
page_fault:
    li r1, CTL_FAULT_CAUSE
    load r0, [r1]
    subi r0, #2
    brnz r0, failed
    li r1, CTL_FAULT_ACCESS
    load r0, [r1]
    subi r0, #1
    brnz r0, failed
    li r1, CTL_FAULT_ADDR
    load r0, [r1]
    li r1, #DEMAND_VA
    sub r0, r0, r1
    brnz r0, failed
    li r1, #FAULT_COUNT
    load r0, [r1]
    addi r0, #1
    store r0, [r1]
    ldi r0, #11
    li r1, #DEMAND_VA
    li r2, #DEMAND_PA
    li r3, CTL_FRAMES
    load r3, [r3]
    call map_page
    brnz r0, failed
    ; Mapping a zero page must not allocate a data backing frame.
    li r1, CTL_FRAMES
    load r0, [r1]
    sub r0, r0, r3
    brnz r0, failed
    pop r6
    pop r5
    pop r4
    pop r3
    pop r2
    pop r1
    pop r0
    eret

; Relative branches survive copying. No absolute code pointers in this template.
user_template:
    li r1, #DEMAND_VA
    load r0, [r1]
    brnz r0, user_failed
    ldi r0, #123
    store r0, [r1]
    ldi r0, #0
    load r0, [r1]
    trap #0
user_failed:
    trap #99
user_end:
