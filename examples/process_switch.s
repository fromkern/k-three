; Two cooperative guest processes in separate ASIDs, NOT Linux.
; Both use the same code/data VAs; private data and stacks map different frames.
; A supervisor handler saves r0..r6/PC/SP/ASID in protected task records and
; selects the return context through MMIO before ERET. No host scheduling hook.
.include "firmware/control.inc"
.equ USER_PAGE, 59049
.equ USER_DATA, 19683
.equ USER_STACK, 10935
.equ DONE_COUNT, 1500
.equ YIELD_COUNT, 1501
.equ DONE_1, 1502
.equ DONE_2, 1503
.equ CONTEXT_1, 1600
.equ CONTEXT_2, 1620

_start:
    li r7, #2187
    ; Allocate a supervisor staging alias for the shared immutable user text.
    li r1, CTL_ASID
    ldi r0, #0
    store r0, [r1]
    ldi r0, #3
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

    ; Create process 1: code/data VAs match, backing data/stack differs.
    li r1, CTL_ASID
    ldi r0, #1
    store r0, [r1]
    li r1, CTL
    ldi r0, #4
    store r0, [r1]
    li r1, CTL_STATUS
    load r0, [r1]
    brnz r0, failed
    ldi r0, #13
    li r1, #USER_PAGE
    li r2, #USER_PAGE
    call map_page
    brnz r0, failed
    ldi r0, #11
    li r1, #USER_DATA
    li r2, #19683
    call map_page
    brnz r0, failed
    ldi r0, #11
    li r1, #10206
    li r2, #11664
    call map_page
    brnz r0, failed
    ldi r0, #5
    li r1, #0
    li r2, #0
    call map_page
    brnz r0, failed
    ldi r0, #3
    li r1, #CTL
    li r2, #CTL
    call map_page
    brnz r0, failed

    ; Create process 2: code/data VAs match, backing data/stack differs.
    li r1, CTL_ASID
    ldi r0, #2
    store r0, [r1]
    li r1, CTL
    ldi r0, #4
    store r0, [r1]
    li r1, CTL_STATUS
    load r0, [r1]
    brnz r0, failed
    ldi r0, #13
    li r1, #USER_PAGE
    li r2, #USER_PAGE
    call map_page
    brnz r0, failed
    ldi r0, #11
    li r1, #USER_DATA
    li r2, #20412
    call map_page
    brnz r0, failed
    ldi r0, #11
    li r1, #10206
    li r2, #12393
    call map_page
    brnz r0, failed

    ; Initial process-2 descriptor: r0..r6, PC, user SP, ASID.
    ; Unwritten RAM is zero. Only r4, PC, SP and ASID need nonzero initialization.
    li r1, #1624
    ldi r0, #222
    store r0, [r1]
    li r1, #1627
    li r0, #USER_PAGE
    store r0, [r1]
    addi r1, #1
    li r0, #USER_STACK
    store r0, [r1]
    addi r1, #1
    ldi r0, #2
    store r0, [r1]

    ; Kernel text and stack are supervisor-only. The trap ASID remains zero.
    li r1, CTL_ASID
    ldi r0, #0
    store r0, [r1]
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

    ; Enter process 1 from its supervisor bootstrap mapping.
    li r1, CTL_ASID
    ldi r0, #1
    store r0, [r1]
    li r1, CTL
    ldi r0, #5
    store r0, [r1]
    li r1, CTL_STATUS
    load r0, [r1]
    brnz r0, failed
    li r1, CTL_USER_ENTRY
    li r0, #USER_PAGE
    store r0, [r1]
    li r1, CTL_USER_STACK
    li r0, #USER_STACK
    store r0, [r1]
    ldi r4, #111
    li r1, CTL
    ldi r0, #7
    store r0, [r1]
failed:
    ldi r0, #-1
    halt

; Inputs r0 flags, r1 VA, r2 PA, staged CTL_ASID. Returns status in r0.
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
    subi r0, #5
    brnz r0, failed
    li r1, CTL_SAVED_ASID
    load r6, [r1]
    mov r0, r6
    subi r0, #1
    brz r0, from_one
    subi r0, #1
    brnz r0, failed
    li r2, #CONTEXT_2
    li r3, #CONTEXT_1
    jmp save_context
from_one:
    li r2, #CONTEXT_1
    li r3, #CONTEXT_2
save_context:
    ; Copy the software-saved registers from the kernel stack into the task record.
    mov r4, r7
    addi r4, #6
    ldi r5, #7
save_register:
    load r0, [r4]
    store r0, [r2]
    addi r4, #-1
    addi r2, #1
    subi r5, #1
    brnz r5, save_register
    li r1, CTL_SAVED_PC
    load r0, [r1]
    store r0, [r2]
    addi r2, #1
    li r1, CTL_SAVED_SP
    load r0, [r1]
    store r0, [r2]
    addi r2, #1
    store r6, [r2]

    li r1, CTL_TRAP_CODE
    load r0, [r1]
    brz r0, process_exit
    subi r0, #1
    brnz r0, failed
    li r1, #YIELD_COUNT
    load r0, [r1]
    addi r0, #1
    store r0, [r1]
    jmp select_next
process_exit:
    ; Each ASID may exit once; duplicate exit cannot manufacture success.
    li r1, #YIELD_COUNT
    add r1, r1, r6
    load r0, [r1]
    brnz r0, failed
    ldi r0, #1
    store r0, [r1]
    li r1, #DONE_COUNT
    load r0, [r1]
    addi r0, #1
    store r0, [r1]
    subi r0, #2
    brz r0, all_done
select_next:
    mov r2, r3
    addi r2, #7
    load r0, [r2]
    li r1, CTL_SAVED_PC
    store r0, [r1]
    addi r2, #1
    load r0, [r2]
    li r1, CTL_SAVED_SP
    store r0, [r1]
    addi r2, #1
    load r0, [r2]
    li r1, CTL_SAVED_ASID
    store r0, [r1]
    li r1, CTL_STATUS
    load r0, [r1]
    brnz r0, failed
    ; Install the selected task's r0..r6 in the frame consumed by POP/ERET.
    mov r2, r3
    mov r4, r7
    addi r4, #6
    ldi r5, #7
restore_register:
    load r0, [r2]
    store r0, [r4]
    addi r2, #1
    addi r4, #-1
    subi r5, #1
    brnz r5, restore_register
    pop r6
    pop r5
    pop r4
    pop r3
    pop r2
    pop r1
    pop r0
    eret
all_done:
    li r1, #DONE_1
    load r0, [r1]
    subi r0, #1
    brnz r0, failed
    li r1, #DONE_2
    load r0, [r1]
    subi r0, #1
    brnz r0, failed
    li r1, #YIELD_COUNT
    load r2, [r1]
    mov r0, r2
    subi r0, #2
    brnz r0, failed
    ldi r0, #42
    ldi r1, #2
    halt

; Same code and virtual addresses in both tasks. r4 holds the private marker.
user_template:
    li r1, #USER_DATA
    store r4, [r1]
    ldi r0, #77
    ldi r2, #12
    ldi r3, #13
    ldi r5, #15
    ldi r6, #16
    push r4
    trap #1
    subi r0, #77
    brnz r0, user_failed
    pop r0
    cmp r0, r0, r4
    brnz r0, user_failed
    load r0, [r1]
    cmp r0, r0, r4
    brnz r0, user_failed
    mov r0, r2
    subi r0, #12
    brnz r0, user_failed
    mov r0, r3
    subi r0, #13
    brnz r0, user_failed
    mov r0, r5
    subi r0, #15
    brnz r0, user_failed
    mov r0, r6
    subi r0, #16
    brnz r0, user_failed
    trap #0
user_failed:
    trap #99
user_end:
