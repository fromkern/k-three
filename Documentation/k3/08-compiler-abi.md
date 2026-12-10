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
are accepted as pointer-like values. Object sizes now use logical word units:
sizeof(int/char/pointer)=1; arrays and supported structs report their actual
word extents. _Alignof is one word and __builtin_offsetof uses field word offsets.
This changes the old inconsistent tryte-count sizeof results; see the
[native T27 profile](13-native-linux-abi.md). Character typing/conversions and
full standard-C typing remain incomplete.
Host syscall preservation rules differ from function calls. POSIX userspace C
sketches cannot be assumed to compile with this toolchain.

High labels, string/global pointers, CALL targets and return addresses are encoded
modulo 3^27 by the assembler. Use `k3asm --base ADDRESS` to place an image, and
`k3cc --stack ADDRESS` with `k3vm/k3dbg --stack ADDRESS` to configure a high stack.
The default stack stays at 6560. With MMIO, large low images crossing 6000..6129
must be relocated (the c_os regression uses base 10000). Signed arithmetic keeps
its overflow behavior. Array/pointer indexing, indexed address-of and global
field offsets form encoded addresses modulo 3^27 with a private generated
helper. Valid objects can straddle the signed encoding boundary in either
direction. The helper preserves all registers except the address result r1,
including r5/r6 across CALL, and balances its stack use. It is not exported from
K3O objects. This does not add bounds checks or authorize out-of-object access.
General `p + n`, pointer increment and frame-offset expressions still lack
complete pointer typing and must not be assumed to use this address operation.
Full standard-C function-pointer types remain unsupported.

## Explicit unsigned-32 runtime builtins

`k3cc --u32-runtime PATH` enables `__builtin_k3_u32_` calls with suffixes
`and`, `or`, `xor`, `not`, `add`, `sub`, `mul`, `shl`, `shr`, `clz`, `div`, `mod`.
NOT and CLZ take one argument; others take two. The compiler checks arity and
requires an explicit readable runtime library, such as `runtime/u32.s`.
It appends that assembly only when a builtin is used, producing a self-contained
assembly file. No installed runtime path or host arithmetic callback is assumed.

Calls use r0/r1 and the normal caller preservation of r3/r6, so runtime scratch
registers cannot corrupt the compiler frame/link. Nested calls and use as the
fifth function argument are tested. Values remain ordinary mathematical 27-trit
scalars; the builtin domain and binary wrapping rules are in
[runtime/README.md](../../runtime/README.md). This does not add C unsigned types,
8-bit char, binary C operators or a standard Linux C data model.

```sh
build/k3cc --u32-runtime runtime/u32.s --stack 2000000 \
  examples/binary_runtime.c -o build/binary-runtime.s
build/k3asm --base 1000000 build/binary-runtime.s -o build/binary-runtime.k3b
build/k3vm --stack 2000000 -d build/binary-runtime.k3b
```

The example exercises all twelve operations, nested calls, an array and five
arguments; it halts with r0=42 and r7=2000000. Compilation reports missing library,
arity, source-size and output I/O failures. Source input must be seekable and
cannot contain embedded NUL bytes. These checks prevent silent truncation and
failed writes from being reported as a successful compile.

Scalar `typedef int name` aliases and named function declarations are supported.
`--no-startup` emits functions/data without the implicit main/stack setup, for
assembly kernel entry code. The selected Linux direction preserves the native
ternary ABI and adapts generic code; the binary32 GNU frontend experiment was
kept outside the repository and is not the target compiler.

## Separate compilation

`--link-symbols` emits `.global` declarations for named functions/data and
`.extern` for called functions/prototypes. Normal startup exports `_start`;
`--no-startup --link-symbols` emits a library unit. Assemble with `k3asm -r` and
link through `tools/k3ld.py`. Generated branch/string labels and embedded helpers
remain local to each object. See [K3O v1](14-relocatable-objects.md) for the
format, checked relocations and limits. This does not supply external global C
declarations, weak visibility, ELF or a GNU C compiler.

Named prototypes and definitions must agree on argument count. Calls are checked
after parsing the whole unit, so definitions may follow their callers and mutual
recursion still works. Functions supplied by assembly or another object need a
named prototype. Empty parameter lists mean zero arguments in this subset;
variadic/unprototyped C calls are unsupported. Duplicate definitions, conflicting
counts, undeclared calls and a nonzero-argument startup main reject at compile
time. This checks word-count calling conventions, not complete C type safety.
The compiler allows at most 1,024 function names and 16,384 call records as host
tool limits.

Code generation is staged until parsing, call checks and runtime input reading
succeed. Those failures preserve an existing output file and emit no partial
assembly on stdout. Final destination I/O is checked and can still leave a
partial file on an actual write failure; the k3native wrapper adds atomic file
publication. These semantics do not promise transactional host filesystem I/O.

Native `(int)`/word-alias casts and word-pointer casts preserve the existing
single T27-cell representation and unary-expression precedence. They perform no
binary narrowing, unsigned conversion or GNU wide-type legalization. Boundary
and pointer round-trip regressions execute alongside the existing ABI suite.

Static functions retain translation-unit linkage in K3O, including a definition
following an earlier static prototype. Repeated private helper names resolve
independently across objects. Conflicting linkage and called-but-undefined static
functions reject. Static word globals, arrays and word-pointer/string data also remain private
in their object. Static local storage and static struct declarations remain
unsupported. Unsupported
const/enum keywords now reject explicitly instead of being tokenized as int.
