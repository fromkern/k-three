; SPDX-License-Identifier: EUPL-1.2
; Explicit VM fixture invokes the documented C ABI, not Linux process entry.
.global _start
.extern fn_fixture_options
.extern fn_fixture_result
.extern fn_tr_entry_call
_start:
    li r7, #5900
    push r6
    push r3
    call fn_fixture_options
    pop r3
    pop r6
    mov r4, r0
    li r0, #2
    li r1, arguments
    li r2, environment
    push r6
    push r3
    call fn_tr_entry_call
    pop r3
    pop r6
    brnz r0, failed
    push r6
    push r3
    call fn_fixture_result
    pop r3
    pop r6
    halt
failed:
    li r0, #-1
    halt
arguments:
    .word program_name
    .word argument
    .word 0
environment:
    .word entry_value
    .word 0
program_name:
    .string "probe"
argument:
    .string "argument"
entry_value:
    .string "ENTRY=ternary"
