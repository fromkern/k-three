# Native T27 Linux port direction

On 2026-12-10 the user selected **the ternary ABI with adaptations to Linux's
common code**, rather than an 8-bit-byte/32-bit-int compatibility ABI. The
reference ISA remains 27-trit balanced ternary with 729-word pages and full
modulo-3^27 pointer representation. This is the port direction, not a claim
that upstream Linux or a conforming GNU C target is implemented.

## Implemented word storage profile: t27-word-v1

The current compiler allocates one logical word per scalar and per string
character, as it did before this decision. `int` has the native symmetric range
[-3812798742493,3812798742493]. Pointers occupy one word and use the architectural
signed representation of all 3^27 logical addresses. Calling registers and
stack frames retain the conventions in [the compiler ABI](08-compiler-abi.md).

Object sizes now use the same **logical word units as allocation and pointer
indexing**. `sizeof(int)`, `sizeof(int*)`, `sizeof(void*)` and the character
storage query `sizeof(char)` return 1. Array/object/field sizes and struct type
sizes reflect their actual word extents; string sizes include the terminator.
The supported struct model concatenates scalar/array fields with no padding.
`_Alignof` / `__alignof__` return one word, and `__builtin_offsetof` reports the
actual field word offset. Hardware trytes still have nine trits; packed-tryte
access remains explicit through LDT/STT and is not ordinary scalar storage.

This fixes a real inconsistency: old sizeof reported three trytes for int and
pointers even though indexing/allocation used words. **Recompiling a source that
used those results changes its behavior.** Instruction encodings, image v3,
argument registers and existing scalar/array/struct storage are unchanged.
Aggregate address-of now points to the same base used by field/index access;
pointer-element and field addresses preserve that base. Unknown/incomplete
sizeof operands and unknown offsetof fields are errors rather than invented
sizes. Tests check actual pointer access through those computed layouts.

Compiler numeric markers are `__K3_C_ABI_VERSION__=1`, `__K3_WORD_UNITS__=1`,
`__K3_WORD_TRITS__=27`, `__K3_TRYTE_TRITS__=9`, and
`__K3_WORD_MAX__=3812798742493`. These describe this experimental profile and
are not ISO C/GNU C conformance claims. Scalar `typedef int name` aliases and
named function prototypes are supported, including pointer/array/struct/callback
aliases. Aliases cannot be shadowed. `--no-startup` emits a library
translation unit without an implicit main/stack initialization for assembly
kernel entry code to call.

Native character declarations/conversions, _Bool, qualifiers, struct pointers
and callback types are now implemented in the word storage profile. Plain/signed
char values range from -9841 to 9841; unsigned char ranges from 0 to 19682.
Conversions reduce modulo 3^9, with balanced encoding for signed char. Each
ordinary character still occupies one logical word. Signed long has the native
27-trit range and one-word storage. These are native choices, not an 8-bit-byte
or binary32 ABI and not a conforming ISO C CHAR_BIT/data model.

Native unsigned int/long now have range `[0,3^27-1]`, encoded in one word.
They wrap modulo `3^27` and compare in natural order. Unsigned right shift floors
by powers of three; signed ISA right shift retains its rounding behavior.
Multiplication/division/modulo/shift support is compiled from native trit/word
algorithms, not a host or binary-width compatibility backend.

Native signed-word enums, numeric constant expressions, GNU typeof and
omitted-middle conditionals are now implemented. They preserve native radix and
range rules; constant shifts are powers of three rather than host binary shifts.
Typed nested/field/index initializers and static subobject-address relocations
are also implemented. Fixed-size array pointers retain their native word strides.
GNU statement expressions and native union/anonymous-member layouts are implemented.
Multiword long long, aggregate calling conventions and full GNU C semantics
are still missing. Unsupported wider types
reject rather than alias a single native word. Host predefined types are
not evidence of target semantics. See [native types](15-native-types.md).

## Required generic Linux adaptations

- Native cell arithmetic/flags must use trit/word units, not binary BITS_PER_LONG
  assumptions. The current C shifts already use ternary ISA SHL/SHR (powers of
  three; right shift rounds), while / and % truncate toward zero. They are not
  binary operators. Merely defining BITS_PER_LONG as 27 would be incorrect.
- PAGE_SHIFT/PAGE_MASK binary shift-and-mask formulas cannot express 729-word
  pages. PFN/address conversion, page alignment and range checks must use
  ternary arithmetic and preserve the signed pointer encoding, including its
  representation boundary. Native kernel code must use checked address helpers
  where raw signed arithmetic could overflow or cross the namespace boundary.
- Bitmap/allocation algorithms need explicit native cell representations and
  ternary grouping/split/merge rules. A binary buddy allocator cannot be made
  ternary by changing its maximum order constant.
- Fixed binary external formats retain their binary meaning. Network octets,
  ELF/file structures, u32/u64 protocol fields and checksums need explicit
  serialization and software operations. The tested unsigned-32 runtime helps
  with those formats; it does not change native int into a 32-bit C type. A
  native word cannot represent all binary u64 values by a simple typedef.
  The explicit two-limb `linux/native/lib/u64.c` component now supplies tested
  binary64 arithmetic and octet codecs without changing this native C profile.
- Kernel type/layout assertions, varargs, atomics, inline assembly, compiler
  builtins, object/link formats and libc/UAPI interfaces require a native
  specification and implementation. No host sizeof/bit-width value is accepted
  as evidence of a ternary ABI.

The temporary GNU GIMPLE experiment used a binary32 frontend layout and is
**not the selected Linux target**. Its source/probes were retained outside the
repository in `/tmp/k3-gnu-b32-experiment` for review. No binary32 compiler or
GCC plugin was merged into the project. Existing k3cc/native word work and the
independent binary-protocol helpers remain local and tested.

The real upstream 6.18.67 probe still stops at the missing native target
compiler/object tools. Native generic-library adaptations can be exercised with
the experimental word compiler, but an upstream kernel build/boot must be
verified separately. See [the port status](../../linux/arch/k3/PORTING.md).

The first implemented common-code adaptations are
[the native page/address/order helpers](../../linux/native/README.md). Their
2,192-vector guest oracle covers the signed representation cut, architectural
namespace ends and ternary allocation orders. Host preprocessing supplies
header/macro expansion only; k3cc still generates the native T27 instructions.

Native short now has 18 trits in one word cell. Architecture type headers
separate native arithmetic from explicit binary field aggregates; the real
upstream host modpost executable builds, while native module ingestion remains
incomplete. See [native types and modpost](20-native-types-modpost.md) for the
current contracts and verified stages; earlier prerequisite blockers above
describe historical steps.
