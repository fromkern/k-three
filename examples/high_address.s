; Assemble with --base 7625597484981 to halt at the final logical address.
; Two full-word literals and a register jump; no dense low-address padding.
    li r0, #42
    li r1, done
    jmp r1
done:
    halt
