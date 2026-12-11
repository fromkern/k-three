<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Native overflow and offset code generation

## Overflow flags

`k3cc` and `k3-linux-cc` implement ordered `-fwrapv` / `-fno-wrapv` and
`-fwrapv-pointer` / `-fno-wrapv-pointer` options. `-fno-strict-overflow` enables
both; `-fstrict-overflow` disables both. Signed wrapping applies to addition,
subtraction, multiplication, increments and compound assignments. Results are
reduced modulo 3^27 and represented as balanced native words. Constant folding
and guest execution use the same native domain. Default signed overflow traps
or rejects as before. Comparisons, division and shifts retain their existing
rules; these flags do not make overflowing left shifts wrap.

Pointer wrapping covers constant address arithmetic, scaled strides and static
symbol addends. Static symbols use explicit WRAP27 relocations in K3O and ELF
transport (private ELF type 4); existing ABS27/BASE27 remain namespace checked.
Runtime pointer addressing already uses native encoded addresses. Neither mode
checks C object bounds. No binary-width pointer or integer ABI is introduced.
The arithmetic runtime executes native trit algorithms; its internally bounded
primitive arithmetic remains checked to avoid recursively lowering its own
multiply helper.

## Assembly and offsets

The frontend recognizes `asm`, `__asm__`, `__asm` and optional volatile spelling.
Basic native templates are supported at function and file scope. Extended
assembly supports no outputs, constant `i`/`n` input operands, empty clobbers,
and `%0`, `%c0`, `%n0`, `%%` substitution. Templates require nonzero ASCII.
Register/memory operands, outputs, nonempty clobbers and asm goto reject.
This subset supports kernel offset markers, not general GNU inline assembly.
`-fverbose-asm` emits actual function/frame/parameter metadata.

The pinned upstream 6.18.67 Kbuild probe defines `__KERNEL__`, compiles actual
upstream compiler declarations, and executes native ftrace union-alias checks.
Unchanged `linux/kbuild.h` DEFINE/OFFSET/COMMENT/BLANK macros generate assembly;
upstream sed-offsets extracts ten checked constants, including pointer size 1,
ftrace sizes 5 and 6, and the native signed maximum 3812798742493. No host
sizeof, fabricated offsets or substituted kernel headers provide these values.

The isolated module-tool probe now builds the complete actual host modpost
executable and generates 219 native device-table markers. Full native module
ABI support remains incomplete, and transport v1 is explicitly rejected at
module ingestion. Top-level prepare now reaches kernel/bounds.s and stops at the legacy bitops
header. See [diagnostics and sections](21-native-diagnostics-sections.md).
