# Native unsigned-32 software helpers

`u32.s` implements twelve binary integer operations using the existing balanced
ternary ISA: AND, OR, XOR, NOT, add, subtract, multiply-low, shift left,
logical shift right, count-leading-zeros, unsigned divide and remainder. These helpers are prerequisites
for a future binary C integer lowering pass. They are not a GNU C compiler,
ELF toolchain, Linux C ABI or a change to ternary SHL/SHR semantics.

Inputs are mathematical integers in 0..4294967295, carried exactly in 27-trit
registers. r0 is the first argument/result; r1 is the second argument or shift
count. r1..r5 are scratch. r6 is the CALL return link; r7 is unchanged on return.
Multiply needs six writable stack words. Unary NOT/CLZ ignore input r1.
`__k3_u32_div` and `__k3_u32_divmod` share an entry: quotient returns in r0,
remainder in r1. `__k3_u32_mod` returns the remainder in r0 and needs one writable
stack word. There are thirteen entry names for twelve operations.
The routines assume valid unsigned-32 arithmetic inputs; they do not validate
arbitrary ternary values or define results outside that domain.

Add, subtract and multiply return modulo 2^32. Shift counts outside 0..31
(including negative values) return zero. CLZ(0) returns 32. NOT complements
exactly 32 bits. There are no new opcodes or host arithmetic callbacks.
For a zero divisor the helpers define quotient zero and remainder equal to the
dividend; a conforming C frontend may instead insert its own trap/diagnostic.

AND/OR/XOR extract bits from high to low using comparisons and subtraction.
Right shift rebuilds selected bits using a read-only power-of-two table.
Left shift doubles and reduces modulo 2^32. Multiply splits both arguments into
16-bit limbs: each product and the 33-bit cross-term sum fit the ternary word;
the cross term is reduced before composing the low 32 bits. No full 32x32
product is attempted with a ternary MUL, which could overflow its 27-trit word.
These are straightforward reference routines, with no constant-time or speed
claim. A backend can replace them with better sequences after verification.
Division walks quotient bits from high to low, checking the divisor against a
safe threshold before multiplying by a power of two. Every attempted product
fits unsigned 32 bits, avoiding full-word ternary multiplication overflow.

```asm
    li r7, #2000000
    li r0, #4294967295
    li r1, #2
    call __k3_u32_mul     ; r0 = 4294967294
    halt
    .include "u32.s"
```

Place/copy `u32.s` beside the source above, or use an absolute include path.
Relative includes resolve from the including source file. Assemble with a high
`--base` and configure the same VM `--stack`. Image code
and the power table need readable/executable mappings; the stack needs writable
RAM. The library contains no program entry point or device access.

The checked-in assembly is generated deterministically by
`python3 tools/scripts/k3_gen_u32.py`; `--check` verifies it is current.
`tests/test_u32_runtime.py` assembles and executes 2,912 boundary/random vectors
and checks results against independent Python binary arithmetic, plus stack
balance after each batch. It uses high image/stack addresses and runs with both
release and sanitized VM/assembler builds through `make test` / `make debug`.
The test does not execute equivalent arithmetic on the host in place of guest
instructions. `k3cc --u32-runtime runtime/u32.s` now offers explicit
`__builtin_k3_u32_*` calls using these helpers; see the
[compiler ABI](../Documentation/k3/08-compiler-abi.md) and
`examples/binary_runtime.c`. The compiler embeds the library when used and
preserves its frame/link around calls. Conforming C types/operator lowering,
signed/wider legalization and GNU C frontend integration remain work.

## Native unsigned words

`uword.c` implements the natural ternary word domain `0..3^27-1` in encoded
T27 storage. It is separate from the binary protocol helpers above. `k3cc`
embeds its native C definitions only when unsigned multiplication, division,
remainder or shifts need them; it does not compile those operations on the host.
The definitions are private per native object, including separately linked units.

Products wrap modulo `3^27` using balanced-trit extraction and bounded modular
addition. Division uses natural base-three long division with an explicit carry
trit. Shifts use powers of three, with floor rounding for unsigned right shift.
No `2^32`/`2^64` arithmetic model is substituted for native words. The compiler
ABI document describes conversions and the experimental zero/out-of-range rules.
`make unsigned-test` and `make unsigned-debug` compare actual guest operators
against independent Python arithmetic over 132 full-range pairs at two placements.
