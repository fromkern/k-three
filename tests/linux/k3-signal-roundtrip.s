; SPDX-License-Identifier: EUPL-1.2
; Dedicated signal-context test vector. Link this object first so ASID 1
; can map the supervisor transition on the page containing _start.
.global _start
.extern fn_k3_signal_test_setup
.extern fn_k3_signal_test_handle
_start:
    li r7,#2000000
    li r0,_start
    li r1,user
    li r2,resume
    call fn_k3_signal_test_setup
    brnz r0,end
    li r0,handler
    setvec r0
    li r2,#531441
    ldi r0,#5
    store r0,[r2]
    ldi r1,#16
    ldi r0,#7
    store r0,[r2]
    li r0,#-33
    halt
user:
    li r0,#41
    trap #19
    trap #23
resume:
    trap #20

handler:
    push r0
    push r0
    push r1
    push r2
    push r3
    push r4
    push r5
    push r6
    li r0,#531454
    load r0,[r0]
    mov r1,r7
    addi r1,#7
    store r0,[r1]
    li r1,#531450
    load r1,[r1]
    subi r1,#20
    brz r1,finish
    mov r0,r7
    call fn_k3_signal_test_handle
    brnz r0,end
    pop r6
    pop r5
    pop r4
    pop r3
    pop r2
    pop r1
    pop r0
    addi r7,#1
    eret

finish:
    ; Check user SP, mode and ASID saved upon the second trap.
    li r1,#531468
    load r1,[r1]
    li r2,#59700
    sub r1,r1,r2
    brnz r1,bad
    li r1,#531454
    load r1,[r1]
    subi r1,#1
    brnz r1,bad
    li r1,#531453
    load r1,[r1]
    subi r1,#1
    brnz r1,bad
    mov r1,r7
    addi r1,#6
    load r0,[r1]
    addi r7,#8
    halt
bad:
    li r0,#-34
end:
    halt
