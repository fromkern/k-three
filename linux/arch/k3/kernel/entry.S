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
    li r0, #531451
    load r0, [r0]
    subi r0, #6
    brz r0, handle_irq
    addi r0, #4
    brz r0, check_store_fault
    subi r0, #3
    brnz r0, unhandled_trap

    ; Supervisor breakpoint. The VM has already advanced saved_pc.
    ; Never resume a fault or an unimplemented user syscall as success.
    mov r1, r7
    addi r1, #K3_FRAME_MODE
    load r0, [r1]
    brnz r0, unhandled_trap
    li r0, #531450
    load r0, [r0]
    subi r0, #3
    brz r0, trap_return
    jmp unhandled_trap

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
