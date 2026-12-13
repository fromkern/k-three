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
    addi r0, #1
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

.section .data
irq_handler: .word 0
