; SPDX-License-Identifier: EUPL-1.2
; Linux supplies argc, argv, envp and a downward stack in r0, r1, r2 and r7.
; The four-argument C ABI already puts the trap selector and arguments
; in r0, r1, r2, r4. Both the caller's link and frame survive the trap.
.global start
.global fn_tr_syscall
.extern fn_tr_linux_start
start:
    push r6
    push r3
    call fn_tr_linux_start
    ; The exit syscall must never return. Fail closed on a broken ABI.
    trap #-1
    jmp start_failed
start_failed:
    trap #-1
    jmp start_failed
fn_tr_syscall:
    trap #0
    ret
