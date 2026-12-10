; Automatic IRQ preemption of an infinite user loop, NOT Linux.
; No user TRAP or explicit IRQ trigger. The per-VM timer raises IRQ 0 every
; 127 fetched instructions. The protected supervisor handler stops after 5 IRQs.
.include "firmware/control.inc"
.equ USER_PAGE, 59049
.equ IRQ_COUNT, 1500

_start:
    li r7, #2187
    li r1, #IRQ_COUNT
    ldi r0, #0
    store r0, [r1]
    li r1, CTL_ASID
    store r0, [r1]
    li r1, CTL_VA
    li r0, #USER_PAGE
    store r0, [r1]
    li r1, CTL_PA
    store r0, [r1]
    li r1, CTL_FLAGS
    ldi r0, #15
    store r0, [r1]
    li r1, CTL
    ldi r0, #1
    store r0, [r1]
    li r1, CTL_STATUS
    load r0, [r1]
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
    li r0, kernel_irq
    setvec r0
    li r1, CTL_USER_ENTRY
    li r0, #USER_PAGE
    store r0, [r1]
    li r1, CTL_USER_STACK
    li r0, #5000
    store r0, [r1]
    li r1, #IO_TIMER_INT
    ldi r0, #127
    store r0, [r1]
    li r1, #IO_TIMER_CTRL
    ldi r0, #1
    store r0, [r1]
    li r1, CTL
    ldi r0, #7
    store r0, [r1]
failed:
    ldi r0, #-1
    halt

kernel_irq:
    push r0
    push r1
    push r2
    push r3
    push r4
    push r5
    push r6
    li r1, CTL_TRAP_REASON
    load r0, [r1]
    subi r0, #6
    brnz r0, failed
    li r1, CTL_ACTIVE_IRQ
    load r0, [r1]
    brnz r0, failed
    li r1, #IRQ_COUNT
    load r0, [r1]
    addi r0, #1
    store r0, [r1]
    subi r0, #5
    brz r0, done
    pop r6
    pop r5
    pop r4
    pop r3
    pop r2
    pop r1
    pop r0
    eret

done:
    li r1, #IO_TIMER_CTRL
    ldi r0, #0
    store r0, [r1]
    ; Recover the user loop counter; it must have made progress between IRQs.
    mov r2, r7
    addi r2, #6
    load r2, [r2]
    brp r2, passed
    jmp failed
passed:
    ldi r0, #42
    ldi r1, #5
    halt

user_template:
    ldi r0, #0
user_loop:
    addi r0, #1
    brnz r0, user_loop
user_end:
