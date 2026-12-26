; ==============================================================================
; arch/k3/kernel/entry.S
;
; Low-level Linux / Unix Exception and System Call Vector for K-Three.
;
; When the CPU hardware triggers a trap in user mode:
;   1. Hardware saves return PC into EPC (saved_pc)
;   2. Hardware sets mode to KERNEL_MODE
;   3. Hardware jumps to kernel_trap_entry
; ==============================================================================

#include <generated/asm-offsets.h>
.section .text

    ; init_IRQ publishes the handler after line setup with IRQs disabled.
.global fn_k3_install_irq
fn_k3_install_irq:
    li r1, irq_handler
    store r0, [r1]
    ret

.global kernel_trap_entry
kernel_trap_entry:
    ; 1. Save user registers onto the kernel stack (r7)
    push r0                 ; reserve the mode slot above the register prefix
    push r0
    push r1
    push r2
    push r3
    push r4
    push r5
    push r6

    ; Snapshot supervisor control register 13 (saved privilege mode).
    li r0, #531454
    load r0, [r0]
    mov r1, r7
    addi r1, #K3_FRAME_MODE
    store r0, [r1]

    ; Supervisor TRAP_REASON is independent of the interrupted r0.
    li r2, #531451
    load r2, [r2]
    mov r1, r2
    subi r1, #6
    brz r1, handle_irq
    brnz r0, handle_user
    addi r1, #4
    brz r1, check_store_fault
    subi r1, #3
    brnz r1, unhandled_trap

    ; Supervisor breakpoint or the private return instruction below.
    li r0, #531450
    load r0, [r0]
    subi r0, #3
    brz r0, trap_return
    subi r0, #1
    brz r0, restore_user
    jmp unhandled_trap

handle_user:
    ; r7 is the trusted kernel SP minus the exception prefix. Keep the
    ; user SP/PC in the two cells reserved above it by k3_restore_user.
    li r5, user_handler
    load r5, [r5]
    brz r5, unhandled_trap
    mov r0, r7
    addi r0, #K3_FRAME_SIZE
    li r3, #531468
    load r1, [r3]
    store r1, [r0]
    addi r0, #1
    li r6, #531452
    load r1, [r6]
    store r1, [r0]

    ; Release the single hardware context before dispatching to C.
    ; Replacing SAVED_SP also checks that hardware switched stacks.
    store r7, [r3]
    li r3, #531446
    load r0, [r3]
    brnz r0, unhandled_trap
    li r0, dispatch_user
    store r0, [r6]
    addi r6, #1
    load r1, [r6]          ; user ASID
    clr r0
    store r0, [r6]         ; supervisor ASID
    addi r6, #1
    store r0, [r6]         ; supervisor mode
    li r4, #531450
    load r4, [r4]          ; trap code, reason still in r2
    mov r0, r7
    eret

dispatch_user:
    clr r3
    clr r6
    push r6
    push r3
    call r5
    jmp unhandled_trap

    ; k3_restore_user(frame, asid, handler). Use a supervisor-origin
    ; trap to stage PC, ASID and mode atomically without mapping any
    ; supervisor instructions into the user's address space.
.global fn_k3_restore_user
fn_k3_restore_user:
    trap #4
bad_user_return:
    jmp unhandled_trap

restore_user:
    li r4, #531452
    load r2, [r4]
    li r3, bad_user_return
    cmp r2, r2, r3
    brnz r2, unhandled_trap
    mov r3, r7
    addi r3, #PT_R2
    load r2, [r3]
    li r5, user_handler
    store r2, [r5]
    addi r3, #1
    load r1, [r3]
    brz r1, unhandled_trap
    addi r3, #1
    load r0, [r3]

    mov r3, r0
    addi r3, #K3_FRAME_SIZE
    li r5, #531467
    store r3, [r5]          ; trusted SP, validate writable supervisor RAM
    li r5, #531446
    load r2, [r5]
    brnz r2, unhandled_trap
    addi r3, #1
    load r3, [r3]
    store r3, [r4]          ; saved PC
    addi r4, #1
    store r1, [r4]          ; saved ASID, must exist
    load r2, [r5]
    brnz r2, unhandled_trap
    addi r4, #1
    ldi r1, #1
    store r1, [r4]          ; saved mode = user
    mov r7, r0
    pop r6
    pop r5
    pop r4
    pop r3
    pop r2
    pop r1
    pop r0
    addi r7, #1
    load r7, [r7]           ; supervisor-origin ERET leaves r7 untouched
    eret

check_store_fault:
    ; Only recover the single supervisor store below, in ASID zero.
    ; Other memory traps retain their original saved PC and fail closed.
    li r0, #531454
    load r0, [r0]
    brnz r0, unhandled_trap
    li r0, #531453
    load r0, [r0]
    brnz r0, unhandled_trap
    li r0, #531452
    load r1, [r0]
    li r2, guarded_store
    cmp r1, r1, r2
    brnz r1, unhandled_trap
    li r1, store_failed
    store r1, [r0]
    jmp trap_return

unhandled_trap:
    ; A nested trap stops the VM without returning to a faulting PC.
    trap #-1
    jmp unhandled_trap

handle_irq:
    li r5, irq_handler
    load r5, [r5]
    brz r5, unhandled_trap
    mov r0, r7
    push r6
    push r3
    call r5
    pop r3
    pop r6

trap_return:
    ; 3. Restore user registers from kernel stack
    pop r6
    pop r5
    pop r4
    pop r3
    pop r2
    pop r1
    pop r0
    addi r7, #1             ; discard the snapshot, ERET uses control state

    ; 4. Atomic return to interrupted mode and saved PC
    eret

    ; r0=translated RAM address, r1=value. Caller excludes IRQs.
    ; A first write can still fail while allocating the backing frame.
    ; No nested exception slot exists, so refuse an unsafe attempt.
.global fn_k3_guarded_store
fn_k3_guarded_store:
    li r2, #531472
    load r2, [r2]
    brnz r2, store_failed
    li r2, #531462
    load r2, [r2]
    brnz r2, store_failed
    li r2, #531456
    load r2, [r2]
    brz r2, store_failed
    li r2, #531455
    load r2, [r2]
    li r5, kernel_trap_entry
    cmp r2, r2, r5
    brnz r2, store_failed
guarded_store:
    store r1, [r0]
    ldi r0, #0
    ret
store_failed:
    ldi r0, #-14
    ret

.section .data
irq_handler: .word 0
user_handler: .word 0
