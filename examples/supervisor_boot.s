; Reference supervisor/user bring-up, NOT a Linux kernel.
; Run: k3vm --control build/examples/supervisor_boot.k3
; The guest maps its own user page, protects kernel text/stack, enters user mode,
; handles UART/exit traps on a trusted stack, and returns with ERET.
.equ CTL, 531441
.equ CTL_ASID, 531442
.equ CTL_VA, 531443
.equ CTL_PA, 531444
.equ CTL_FLAGS, 531445
.equ CTL_STATUS, 531446
.equ CTL_TRAP_CODE, 531450
.equ CTL_TRAP_REASON, 531451
.equ CTL_USER_ENTRY, 531459
.equ CTL_USER_STACK, 531460
.equ CTL_KERNEL_STACK, 531467
.equ USER_PAGE, 59049

_start:
    li r7, #2187
    li r1, CTL_ASID
    ldi r0, #0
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

    ; Copy a position-independent seven-word user program to its mapped page.
    li r1, user_template
    li r2, #USER_PAGE
    ldi r3, #7
copy_user:
    load r0, [r1]
    store r0, [r2]
    addi r1, #1
    addi r2, #1
    addi r3, #-1
    brnz r3, copy_user

    ; Protect page 2 as a supervisor-only writable kernel stack.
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

    ; Protect kernel code/data page zero as supervisor RX.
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
    store r0, [r1]  ; Validated atomic user entry.
failed:
    ldi r0, #-1
    halt

kernel_trap:
    ; r7 was switched by the CPU to the configured supervisor stack.
    push r0
    push r1
    li r1, CTL_TRAP_REASON
    load r0, [r1]
    subi r0, #5
    brnz r0, failed
    li r1, CTL_TRAP_CODE
    load r0, [r1]
    brz r0, user_exit
    subi r0, #1
    brnz r0, failed
    ; Recover user character and write UART directly; no nested host TRAP.
    mov r1, r7
    addi r1, #1
    load r0, [r1]
    li r1, #IO_UART_DATA
    store r0, [r1]
    pop r1
    pop r0
    eret
user_exit:
    ldi r0, #42
    halt

user_template:
    ldi r0, #'K'
    trap #1
    ldi r0, #'3'
    trap #1
    ldi r0, #'\n'
    trap #1
    trap #0
