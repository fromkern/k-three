<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Native compiler types and upstream components

The compiler now parses typed expression trees before emitting assembly. Variable,
field, typedef and function records retain their types. Lvalues use one address
path for reads, writes, increments, member chains and address-of. This replaces
the previous independent token-pattern assignment handlers.

## Implemented profile

- `int` and signed `long`: native 27-trit balanced values, one word each. Long is
  a distinct declaration type, with the same range and storage as int.
- `unsigned int` and `unsigned long`: the full natural ternary range
  `[0,7625597484986]`, encoded in one T27 word. Arithmetic wraps modulo `3^27`,
  comparisons use natural order, and U/L/UL literals retain their types. Signed
  conversion uses the balanced encoding. Unsigned shifts multiply/divide by
  powers of three; right shift floors. Counts outside 0..26 yield zero in this
  experimental unsigned profile. Division/remainder by zero yield zero, matching
  the existing signed helper's extension.
- Plain/signed `char`: nine-trit balanced values `[-9841,9841]`; `unsigned char`:
  natural ternary values `[0,19682]`. Both occupy one logical word. Conversion
  reduces modulo `3^9`; signed results use the balanced representation. Character
  loads, stores, casts, parameters and returns obey these conversions.
- Native `wchar_t` is an int alias from native stddef: 27 balanced trits in one
  word. L-prefixed characters/strings, Unicode scalar escapes and UTF-8 wide
  source decode preserve this domain. Explicit UTF-16 format conversions are
  separate; see [wide characters and ELF](18-wide-characters-elf.md).
- `_Bool`: zero or one, stored in one word. All nonzero scalar inputs convert to
  one. Integer promotions use the native int range.
- `void` functions, `(void)` parameter lists and discards; pointers to void and
  pointers to pointers. Void objects, dereferences and pointer stepping reject.
- `const` and `volatile` at each pointer/declaration level. Const writes and
  implicit referent-qualifier removal reject, including struct and array members.
  Volatile accesses remain actual word loads/stores; qualifiers are not memory
  barriers, atomics, or runtime permission enforcement.
- Struct/union pointers, recursive pointer fields, chained `.` / `->`, arrays including
  one-element fields and multidimensional arrays. Offsets and strides use actual
  logical word extents. Unions use the maximum member extent and zero member
  offsets. Anonymous struct/union members promote names while preserving actual
  overlapping storage. Duplicate promoted names and conflicting tag kinds reject.
  Union aggregate initialization is not implemented and rejects. Incomplete
  by-value objects reject.
- Pointer/array/struct/callback typedefs and checked supported function signatures.
  Pointers to fixed-size arrays and function-pointer fields, arrays, casts,
  address-taking and indirect calls use
  full T27 code addresses, including argument words 5..16 on the stack. The old first-five ABI is preserved.
- Typed pointer arithmetic and logical pointer ordering across the signed address
  encoding cut. Subscripts, stores and increments evaluate an lvalue address once.
- External typed globals and static pointer/callback initializers. Object,
  function, string and subobject addresses use full-width ABS27 relocations,
  including checked signed word addends. Field/subscript addresses, constant
  pointer stepping and selected constant conditionals retain actual type strides.
  Private callback targets remain local to their object. Relocation arithmetic
  applies to logical addresses before encoding; namespace overflow rejects
  unless explicit pointer wrapping selects WRAP27.
- Typed struct/nested array initializers, `.field` and `[constant]` designators,
  chained designators, brace elision, scalar braces, trailing commas and empty
  brace initialization. Continuation follows the designated subobject. Missing
  members are zero-filled, and later initializers replace earlier subobjects.
  Local scalar elements accept runtime expressions with normal conversions;
  static elements require numeric or supported pointer constants. Character
  arrays accept native string literals, with an omitted terminator only when
  the array exactly fits the literal's code units without the terminator.
- Native signed-word enums, sequential or constant-expression enumerators,
  and enum constants in array bounds and switch cases. Duplicate names/cases,
  incomplete objects and out-of-range enumerators reject. Enumerator visibility
  ends with its block; typedef/tag shadowing remains unsupported.
- GNU statement expressions with scoped locals, nesting, native lvalue/scalar/
  pointer/array/function and void results, unevaluated sizeof/typeof operands,
  short circuiting and nonlocal return/break/continue. Fixed function frames and
  saved expression-entry stack positions preserve live outer temporaries.
  Ordinary local variables may shadow outer locals; names expire with their scope.
- Unevaluated GNU `typeof` / `__typeof__` / `__typeof`, retaining qualifiers,
  arrays and callback types. GNU omitted-middle `a ?: b` evaluates `a` once.
- Numeric constant expressions fold with native range, modulo and radix rules,
  including short circuiting, casts, sizeof, enum names and word array bounds.
  Signed constant overflow rejects by default; explicit wrapping flags select
  modulo 3^27 for addition/subtraction/multiplication. Evaluated constant
  division by zero still rejects.
- Unevaluated expression `sizeof`, word alignment and field offsets. Native
  character literals/strings support simple, octal and hexadecimal escapes bounded
  by the nine-trit code-unit domain. Adjacent literals concatenate. String data is
  emitted as native words, avoiding the assembler's host-byte string buffer.

The existing profile still permits implicit native word/address interchange and
word views of contiguous objects. This extension is preserved for MMIO and native
port components; it is not ISO C type safety. Qualifier checks apply to ordinary
pointer conversions. Explicit casts can remove qualifiers, as in C.

Basic native assembly and constant `i`/`n` input operands are supported. Typed
`__builtin_offsetof` handles aggregate aliases and nested field/array designators
with native word offsets. See [overflow and offset code generation](19-overflow-offset-codegen.md).

## Limits

This is not a complete ISO C or GNU C compiler. Multiword integers,
general attributes and register/memory/output/clobber inline asm,
variadic calls, VLA, inferred array bounds, GNU range designators and complete
recursive C declarators are not implemented. Non-int return types require an earlier
function declaration. Calls support at most sixteen scalar arguments; aggregate
passing/returns, aggregate statement-expression results, aggregate copying,
union aggregate initialization and static local storage are unsupported.
Overridden local initializer expressions currently execute in source order;
the profile does not promise that discarded initializers are unevaluated. Typedef shadowing and
some valid deep qualifier conversions are rejected conservatively.

Pointer arithmetic does not check object bounds. Stack/frame adjustment still
uses signed arithmetic, so a stack spanning the encoding cut is unsupported.
Compilation rejects token, identifier, expression-depth and storage limits rather
than silently truncating source. Ordinary strings are native code units; binary
file/network strings still need explicit external encoding boundaries.

Unsigned multiply/divide/modulo/shift helpers are pure native C from
`runtime/uword.c`, embedded as bounded source strings and compiled by this
frontend only when needed. Helper symbols remain private per K3O object. They
use balanced trit extraction and natural ternary long division, not host
arithmetic or binary u32/u64 emulation. Add/sub and comparisons use bounded
native ring operations. Separately linked objects test duplicate private runtimes.

The word storage units and native ternary value domains must not be presented as the
binary C byte model expected by existing Linux headers. General Linux adaptations
and the remaining compiler features must be completed before a real kernel build.

## Actual upstream source execution

With the pinned source from `linux/upstream.json` available:

```sh
make upstream-components-test LINUX_SOURCE=/path/to/linux-6.18.67
```

Tests verify exact source SHA-256 values and compile the complete, unmodified
`lib/memcat_p.c`, `lib/argv_split.c` and `lib/math/lcm.c` through the native compiler, K3O assembler
and linker. Each executes at two placements, one putting real allocations across
the pointer encoding cut. Cases cover array merging, empty inputs, whitespace,
optional argument counts, release and both allocation failure paths.

Dependencies are supplied by explicitly isolated component headers and real
bounded native arena/first-fit allocation, string helpers and native math.
The GCD/LCM test also applies a narrow native branch to real upstream `gcd.c`,
keeps the binary branch intact, and verifies patch reversal byte for byte. They do not supply
Linux slab, module exports, upstream headers or Kbuild. Results in
`build/upstream-memcat/result.json`, `build/upstream-argv/result.json` and
`build/upstream-lcm/result.json` record
that scope. These tests establish reuse of real source algorithms, not a kernel
build, boot log, `start_kernel()` or native userspace.


The separate [Kbuild object probe](17-native-toolchain.md) compiles three actual
upstream compiler headers with a native selector, tracks their dependencies and
executes the resulting native component objects. This broader header evidence
does not change the isolated ABI scope of the three upstream library tests above.

Native 18-trit short types, checked word-layout attributes and architecture
type headers are documented in [native types and modpost](20-native-types-modpost.md).
