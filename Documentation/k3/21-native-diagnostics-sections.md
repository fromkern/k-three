<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Native diagnostics and sectioned ELF transport

## Diagnostics

`k3cc` implements native warning groups and stages its output until warning-as-
error checks pass. `k3-linux-cc` forwards backend diagnostic options to this
frontend. The host compiler still supplies preprocessing only.

`-Wall` enables unused-variable, return-type, implicit-function-declaration,
strict-prototypes and native-main checks. `-Wextra` enables unused-parameter,
missing-field-initializers, type-limits, shift-negative-value and sign-compare.
Explicit options also cover missing-prototypes, missing-declarations,
pointer-sign, override-init and frame-larger-than=N. Negative switches control
those checks; `-Werror`, `-Wno-error` and per-group error overrides control their
severity. Frame limits are native word-cell counts, matching target sizeof.
Implicit C types already cause unconditional parser/type errors; warning options
do not weaken those constraints.

These checks use native symbols, scoped references, declared types, initializer
cursors and function control flow. Narrow-type bounds use 9/18-trit domains.
Signed/natural comparisons use T27 domains; shifts remain ternary operations.
The warning for a negative shift operand describes a native ternary shift and
does not make it undefined or change its result.

Unused-variable means no source reference, rather than full data-flow analysis
of writes and reads. Return analysis handles sequential blocks and if/else;
loops, switches and GNU nonlocal expression flow are conservative. Range checks
cover narrow operands against signed literal bounds. Initializer diagnostics
cover scalar overrides and trailing positional struct fields, with deliberate
zero/designated initialization exempted from the latter. This is an implemented
native diagnostic profile, not complete GCC warning compatibility.

`-Wundef`, date-time and trigraph diagnostics use the actual preprocessor, with
per-warning error controls. A date-time macro under `-Werror=date-time` fails
before publication. No host C type checking or code generation supplies native
warnings. Unsupported warning groups still reject. No native printf-format
analyzer is advertised.

The callee now converts incoming short parameters as well as char/bool values.
An actual raw assembly caller passes an out-of-domain short value and verifies
the native 18-trit conversion, without relying on a C caller to narrow first.

## Native sections and ELF v2

`k3cc --sections` emits native section directives. The assembler accepts unique,
contiguous `.text`, `.rodata`, `.data` and `.bss` extents and emits K3O v2 with an
explicit native-word section map. Existing unsectioned assembly remains K3O v1.
Sections cover every object word; nonzero data or relocation sites in .bss
reject. Re-entry into an earlier section or unknown section names reject.

`k3-linux-cc --k3-object-format=elf-sections` drives these actual backends and
produces ELF64 transport v2. Code is `.text` (ALLOC/EXEC), const data and literals
are `.rodata` (ALLOC), mutable initialized data is `.data` (ALLOC/WRITE), and
zero-initialized mutable storage is `.bss` (ALLOC/WRITE, SHT_NOBITS). Zero cells
are reconstructed when linking; there is no corresponding file payload.

Defined symbols refer to their real sections; each section has its own RELA
table. Serialization symbol/site offsets are eight octets per native word;
relocation addends remain native word displacements. ABS27, BASE27, REL17 and
WRAP27 retain native semantics. A mandatory version-2 K3 ABI note records the
native section map and ternary object alignment. EM_NONE/private flags
0x4b330002 distinguish this experimental transport from version 1.

The decoder bounds metadata and validates native extents/ranges, symbols,
relocations and the complete canonical representation before linking. It rejects
unsupported ELF properties and inconsistent or overlapping metadata. Tests
inspect real readelf output, compare K3O/ELF linked image bytes, execute mixed
legacy/sectioned objects across the signed address encoding cut, and check
malformed-input output preservation.

Section order preserves the original native object offsets. The linker still
lays out objects in input order; section regrouping, linker scripts, arbitrary
kernel section names, symbol extents/types, COMDAT and module metadata remain
unfinished. Native image v3 and VM mapping permissions have not changed; ELF
flags are not proof of W^X enforcement. External raw assembly runtimes without
a section contract reject in sectioned compiler mode. This is not an executable
ELF loader or a complete Linux module ABI.

## Actual upstream stages

The native kernel flag profile now requests sectioned ELF v2. The actual
upstream Kbuild module-tool rule produces a real sectioned empty.o; unchanged
mk_elfconfig consumes it. The full host modpost executable builds and the 219
native device-table markers still pass. The module ingestion guard explicitly
rejects both transport versions until native section/metadata and device-table
reading contracts are complete. The native backend, assembler and linker are
used throughout, with no host machine-code objects substituted.

The top-level probe at `/tmp/k3-native-prepare-diag` passes configuration and
advances beyond diagnostic flags, compiling the real module-tool prerequisites
and reaching `kernel/bounds.s`. The current failure is missing `stdbool.h` from
the legacy architecture bitops header. That header and barrier definitions need
native kernel adaptation; supplying host headers or binary bitop assumptions
would not solve the architectural problem. The same run emits genuine missing-
prototype, undefined-macro and barrier-redefinition diagnostics, recorded in its
log. No completed kernel build, start_kernel or native Linux boot is claimed.
