# Native relocatable objects, K3O v1

The native port needs separate compilation before an upstream kernel link is
possible. K3O is a small reference object format for the existing 27-trit ISA.
It is not ELF, a GNU toolchain target or evidence of a Linux kernel build.
Executable images retain the existing v3 format.

`k3asm -r` assembles at relative word base zero. `.global name` exports a defined
label; `.extern name` explicitly permits an unresolved reference. Other labels
remain local to their object, including compiler-generated labels and runtime
helpers. Declarations emit no words. Ordinary absolute assembly accepts these
declarations but still requires every referenced symbol to resolve locally.

Objects are UTF-8 JSON with exact fields: `format` (`K3O`), `version` (1),
`word_trits` (27), `alignment`, `words`, `symbols`, and `relocations`. Words are
signed mathematical balanced-word values, never host machine instructions.
Symbols contain `name`, relative word `offset`, and boolean `global`.
Relocations contain word `offset`, `type`, `symbol`, and integer `addend`:

| Type | Meaning |
|---|---|
| ABS27 | Full native address of a local or exported symbol, plus addend |
| BASE27 | This object's assigned logical base plus addend; empty symbol |
| REL17 | Symbol plus addend minus the address after this branch instruction |
| WRAP27 | Symbol plus addend modulo 3^27, encoded as a native pointer |

ABS27/BASE27 rewrite a whole literal/data word using the architecture's signed
pointer representation. REL17 rewrites trits 10..26 only and must fit the signed
17-trit branch range. Local relative branches need no relocation. CALL return
literals need BASE27 even for register-indirect calls. Numeric literals stay
absolute constants. LI/JMP/CALL symbolic literals and `.word symbol` use ABS27.
These operands accept `symbol+N` and `symbol-N`, without spaces, where N is a
decimal signed-word magnitude. The symbol retains its 63-character limit.
The assembler records addends even when a local symbol at relative base zero
would underflow; the linker checks the assigned final logical address. Absolute
assembly checks the final address immediately. Addends do not wrap at either
namespace edge. Explicit `.word wrap(symbol+N)` or `.word wrap(symbol-N)`
uses WRAP27 instead; absolute assembly applies the same native modulo rule.
The balanced encoding cut is not an address-space edge.
Relative branch source syntax still accepts a bare label or numeric displacement;
hand-authored K3O REL17 records may carry checked addends.

The linker lays objects out in input order, inserts zero padding to each object's
alignment and rejects namespace/image-capacity overflow, duplicate exports,
missing references, malformed objects and out-of-range relocations. Object-mode
alignment is a power of three; the maximum requested alignment suffices for all
internal boundaries. Absolute assembly continues to support arbitrary positive
word alignments. Symbols use ASCII identifiers of at most 63 characters.

Limits are tool resources: 65,536 words per object/final image, 65,536 symbols,
131,072 relocations, 32 MiB JSON input per object and 1,024 input objects. They
are not architectural memory limits. Final publication is atomic only after
all relocations and image encoding succeed. Object metadata does not certify
a C ABI; callers must use compatible calling/storage conventions.

`k3cc --link-symbols` exports named functions/globals, declares called functions
and prototypes, and gives normal startup the exported `_start` label. Combine it
with `--no-startup` for library units. Generated branch/string labels and embedded
division/runtime helpers stay local, so their repeated names do not collide.
`tools/k3native.py --link-symbols --library` exposes the same path with header
preprocessing. Typed external global-variable declarations and nested static
pointer/callback initializers are supported. Weak visibility is not implemented.

```
build/k3cc --link-symbols --stack 2000000 main.c -o main.s
build/k3cc --link-symbols --no-startup library.c -o library.s
build/k3asm -r main.s -o main.k3o
build/k3asm -r library.s -o library.k3o
python3 tools/k3ld.py --base 4294967296 main.k3o library.k3o -o program.k3b
build/k3vm --stack 2000000 -d program.k3b
```

The linker validates JSON fields, native word ranges, local/exported symbols,
relocation types/sites and resource bounds. It delegates final packed image
serialization to k3asm. Regression cases include a separately linked binary64
protocol component, separately compiled C at four address bases, private repeated helpers, fifth arguments, indirect CALL
return relocation, pointer data, external branches, ternary alignment, malformed
metadata, output preservation and namespace/branch-range overflow.

The native demand-page and timer-preemption builders separately compile/link
the kernel plus page, bitmap, buddy, memory and control components by default.
`--monolithic` retains a single-translation-unit reference build for comparison.

K3O also has an experimental [ELF transport](18-wide-characters-elf.md) with
explicit native relocation records. There are no independent sections, archives,
weak symbols, dynamic linking, COMDAT, linker scripts, debug information or partial
linking. GNU inline assembly is limited to basic templates and constant inputs. These remain blockers for upstream
Linux tooling. This first object format supports native prerequisite components
and executable regression checks without pretending to be a complete linker.

Static C functions are local object symbols. The object regression suite links
two units containing identically named private helpers and verifies both their
execution and absence from the export table.

Static word globals/arrays and word-pointer data are local object symbols too;
regressions include duplicate private data names and relocated string pointers.
Static local storage is not yet implemented.
