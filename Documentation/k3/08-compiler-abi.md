# Experimental k3cc ABI

The backend allocates one 27-trit word per scalar and uses full-width logical word pointers
for pointers, strings, arrays and struct fields. It supports int-like values,
word pointers, address-of/dereference, indexing, strings, simple structs,
recursion, loops, switches and arithmetic. It is not a conforming C frontend.

| Register/location | Role |
|---|---|
| r0, r1, r2, r4 | Arguments 1..4 on entry |
| Caller stack slot | Argument 5; at callee entry `[r7+2]` |
| r0 | Function result |
| r3 | Frame pointer, saved/restored by the caller |
| r5 | CALL/JMP target scratch; not a reliable argument register |
| r6 | Link, saved/restored by the caller |
| r7 | Stack, initialized to 6560 and growing downward |

Arguments are evaluated and pushed, then popped into staging registers
r0/r1/r2/r4/r5. If present, argument five is pushed again before saving r6/r3
and issuing CALL. The callee loads it into r5 before pushing its parameters.
The caller removes the extra argument slot after restoring r3/r6. This is
necessary because assembler CALL overwrites r5 with its destination.

The callee pushes parameters and sets `r3 = r7 + parameter_count`.
Frame word ordinal k is at `r3-(k+1)`. An N-word local array with symbol index
k occupies k..k+N-1; its base is `r3-(k+N)`, and element i is base+i.
Array identity is explicit, including N=1; passing an array produces its base.
Block exits, break and continue release live local words. Calls preserve no
other register values; expression temporaries live on the stack. A return
releases parameters and locals before RET.

Division/modulo truncate toward zero and call a generated ternary long-division
helper, with division by zero yielding quotient/remainder zero. VM shifts round
to nearest and therefore have different semantics. Compiler-generated long
conditionals still use an inverted branch over a JMP; this remains valid with
17-trit branch immediates.

Array bounds, stack/code collisions, complete typing, function arity checking,
aggregate semantics and standard C preprocessing are unfinished. Scalar indices
are accepted as pointer-like values. `sizeof(char)` returns 1 tryte and
`sizeof(int)`/pointers return 3 trytes, while pointer arithmetic advances in
**words**. This mismatch is an explicit open ABI issue, not C compatibility.
Host syscall preservation rules differ from function calls. POSIX userspace C
sketches cannot be assumed to compile with this toolchain.

High labels, string/global pointers, CALL targets and return addresses are encoded
modulo 3^27 by the assembler. Use `k3asm --base ADDRESS` to place an image, and
`k3cc --stack ADDRESS` with `k3vm/k3dbg --stack ADDRESS` to configure a high stack.
The default stack stays at 6560. With MMIO, large low images crossing 6000..6129
must be relocated (the c_os regression uses base 10000). Signed arithmetic keeps
its overflow behavior; pointer arithmetic across the signed boundary is not
silently modular. Full standard-C function-pointer types remain unsupported.
