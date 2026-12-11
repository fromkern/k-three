# Experimental k3cc ABI

The backend allocates one 27-trit word per scalar and uses full-width logical word pointers
for pointers, strings, arrays and struct fields. It supports int-like values,
word pointers, address-of/dereference, indexing, strings, simple structs,
recursion, loops, switches and arithmetic. It is not a conforming C frontend.

| Register/location | Role |
|---|---|
| r0, r1, r2, r4 | Arguments 1..4 on entry |
| Caller stack words | Arguments 5..16; at callee entry `[r7+2]` through `[r7+13]` |
| r0 | Function result |
| r3 | Frame pointer, saved/restored by the caller |
| r5 | CALL/JMP target scratch; not a reliable argument register |
| r6 | Link, saved/restored by the caller |
| r7 | Stack, initialized to 6560 and growing downward |

Arguments are evaluated and pushed, then popped into staging registers
r0/r1/r2/r4/r5. If present, argument five is pushed again before saving r6/r3
and issuing CALL. The callee loads it into r5 before pushing its parameters.
For 6..16 arguments, the caller reverses the evaluated argument block, pops the
first four into registers and leaves arguments 5 onward in ascending stack
slots. The callee copies each stack word into its frame. The caller removes
those words after restoring r3/r6. The first five argument locations are
unchanged; r5 is scratch because assembler CALL uses it for the destination.

The callee pushes parameters and sets `r3 = r7 + parameter_count`.
Frame word ordinal k is at `r3-(k+1)`. An N-word local array with symbol index
k occupies k..k+N-1; its base is `r3-(k+N)`, and element i is base+i.
Array identity is explicit, including N=1; passing an array produces its base.
The compiler stages each function body, then reserves its maximum local slot
extent once below the parameters. Block exits release lexical names and slot
ownership without moving the runtime stack. Expression temporaries stay below
this fixed frame. Each statement expression saves its entry SP in a scoped slot;
break/continue restore the target loop's entry context, preserving any enclosing
expression's temporaries. Return resets SP to r3 before RET, including on early
exits from a nested expression. Calls preserve no other register values.

Division/modulo truncate toward zero and call a generated ternary long-division
helper, with division by zero yielding quotient/remainder zero. VM shifts round
to nearest and therefore have different semantics. Compiler-generated long
conditionals still use an inverted branch over a JMP; this remains valid with
17-trit branch immediates.

Native integer `&` and `|` select the minimum and maximum of each balanced
trit (`-1 < 0 < +1`) respectively; `&=` and `|=` evaluate the destination
once. Constant expressions and runtime lowering use the same 27-trit lattice.
For Boolean flag words with digits 0/1 this is intersection/union. These
operators do not implement binary masks: for example `1 | 2` is 4. Unsigned
word types reinterpret the same trit pattern; narrow operands undergo native
integer promotion. Unary `&` remains address-of. Binary C operator precedence
is preserved; `~` and `^` remain unsupported and diagnosed. The runtime helper
uses real arithmetic/shift instructions; the ISA has no AND/OR opcode.

Opaque `extern struct` objects may be declared and addressed before their
structure is complete. Their layout is not invented: definitions, member
access and `sizeof` require completion. Incomplete external arrays remain
unsupported.

Array bounds, stack/code collisions, complete GNU C typing, aggregate calling
conventions and standard C preprocessing remain unfinished. Supported function
signatures now check return and parameter types as well as arity. Native scalar
word addresses are still accepted at the legacy integer/pointer boundary. Object sizes now use logical word units:
sizeof(int/char/pointer)=1; arrays and supported structs report their actual
word extents. _Alignof is one word and __builtin_offsetof uses field word offsets.
This changes the old inconsistent tryte-count sizeof results; see the
[native T27 profile](13-native-linux-abi.md). Nine-trit character conversions and qualified pointer declarators are implemented;
full standard-C/GNU typing remains incomplete. See [native types](15-native-types.md).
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
Typed `p + n`, `n + p`, `p - n`, pointer differences and increments use this
operation and the pointed-to object's word extent. Pointer ordering follows
logical addresses across the cut. Frame-offset and stack adjustment instructions
still use signed arithmetic; a stack spanning the encoding cut is not supported.
Function pointers use native full-width code addresses. Callback typedefs,
function-pointer fields/arrays and indirect calls with up to sixteen arguments are
tested. General recursive C declarators and all aggregate calling conventions
are not implemented.

## Native scalar variadic calls

A signature ending in `...` retains the same sixteen-argument limit and
register/stack locations as a fixed call. At least one named parameter is
required. Direct declarations, function-pointer types and call arity checks
preserve whether a signature is variadic. Unnamed char, short, Boolean and enum
arguments undergo native integer promotion to int. Long, unsigned word and
full-width pointers retain their types. Floating-point and aggregate calling
conventions remain unsupported and diagnosed.

A variadic callee saves r0/r1/r2/r4 before frame setup or named-parameter
conversions. These four hidden words live at entry SP minus four through minus
one, in argument order. Named parameter copies follow them. r3 still points
to entry SP; return and caller stack cleanup use the existing convention.
`__builtin_va_list` is an array of one opaque three-word record containing the
register-save pointer, incoming stack-argument pointer (entry SP plus two), and
next argument ordinal. Its alignment is one native word, like the supported
scalar argument types. No binary byte slots or host va_list layout are used.

`__builtin_va_start(ap,last)` requires the last named parameter in a variadic
definition and starts at its following ordinal. `__builtin_va_arg(ap,type)`
selects the register save area for ordinals zero through three and the incoming
stack thereafter, advances once, and returns the requested supported scalar.
Use int for promoted narrow types. Pointer calculations use the full-address
native indexing helper. `__builtin_va_copy(dst,src)` copies all three words;
cursors then advance independently. Passing va_list to a helper decays its
array and shares the original cursor. `__builtin_va_end(ap)` poisons the cursor;
subsequent reads/copies/end trap until an explicit restart/copy initializes it.
The cursor ordinal is checked against the sixteen-slot ABI capacity. As in C,
reading past the arguments actually supplied or requesting a mismatched type is
undefined; the caller does not transmit a hidden argument count or type table.
No over-aligned, floating-point or aggregate variadic ABI is claimed.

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

Native scalar, pointer, array, struct and callback typedefs and named function
declarations are supported. Typedef shadowing remains unsupported.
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
format, checked relocations and limits. External typed global declarations,
nested struct/array initializers and field/index designators are supported.
Static pointers include private functions, global subobjects, strings and
constant typed stepping. References use full-width ABS27 relocations with checked
signed word addends. Weak visibility, ELF and a complete GNU C compiler remain
unsupported.

Named prototypes and definitions must agree on supported return/parameter types
and argument count. Top-level parameter qualifiers do not change the signature. Calls are checked
after parsing the whole unit, so definitions may follow their callers and mutual
recursion still works. Functions supplied by assembly or another object need a
named prototype. Empty parameter lists mean zero arguments in this subset;
variadic/unprototyped C calls are unsupported. Duplicate definitions, conflicting
counts, undeclared calls and a nonzero-argument startup main reject at compile
time. This checks the supported native type model and word calling conventions; legacy
word/address interchange is an intentional extension, not complete C type safety.
Non-int-returning functions need an earlier declaration before use.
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
in their object. Static struct objects retain private linkage too. Static local storage remains
unsupported. Const/volatile qualifiers are represented at each declarator level;
enums use a native signed word and checked constant-expression enumerators.
GNU typeof preserves supported type information without evaluating its operand;
omitted-middle conditionals evaluate their first operand once.


GNU statement expressions support scalar, pointer, array/function decay, void
and supported lvalue results. The last direct expression statement determines
the result; a final declaration/control statement or an empty body gives void.
Nested expressions retain their AST and fixed local offsets. Block-local variable
shadowing is supported; typedef/tag shadowing remains limited. See
[native toolchain integration](17-native-toolchain.md) for the real compiler
driver and Kbuild object-rule scope.
