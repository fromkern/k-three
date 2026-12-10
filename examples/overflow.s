; Arithmetic overflow is a trap, not a wrap.
; 3812798742493 is the largest 27-trit value, so adding 1 must trap.
; Expected: r0 = 3812798742493, status trapped, reason overflow.

        li   r0, #3812798742493
        addi r0, #1
        halt
