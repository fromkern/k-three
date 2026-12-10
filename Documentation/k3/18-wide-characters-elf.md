<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Native wide characters and ELF transport

## Character contract

Native `wchar_t` is signed `int`: one 27-trit word, range
`[-3812798742493,3812798742493]`. Plain char stays a balanced nine-trit value
in one-word storage. Pointer sizes, arithmetic, addressing and T27 calling
conventions are unchanged. Native `<stddef.h>` supplies wchar_t, size_t,
ptrdiff_t, NULL and word-based offsetof.

`L'...'` and `L"..."` use native word values. Wide literals support native
hex/octal escapes, Unicode `\u`/`\U` scalar escapes and validated UTF-8 source
characters. Non-BMP characters occupy one native word, with no surrogate split.
Wide strings have int-array type, support same-kind literal concatenation and
initialize fixed-size wchar arrays. Mixed narrow/wide concatenation rejects.
Ordinary character/string behavior remains nine-trit, including narrowing.

`k3/utf16.h` and `lib/utf16.c` define an explicit format boundary. Checked native
code converts Unicode scalars to/from UTF-16 code units and octet pairs in either
byte order. Invalid scalars, isolated surrogates, short buffers and invalid octets
reject without changing outputs. This is native ternary code, not a host Unicode
callback or a binary character ABI. The 56-scalar test oracle uses Python's
independent UTF-16 encoding and executes at two native placements.

The native kernel Makefile patch excludes generic `-fshort-wchar` and
`-funsigned-char` flags for SRCARCH=k3 and retains r3 frame pointers. The driver
still rejects explicit binary-width character flags. Native metadata macros
report wchar as int/27 trits/one word; no 16-bit wchar ABI is advertised.
Other architectures retain their original flags. Linux NLS/EFI uses of u16,
UTF-16 and legacy wchar aliases still need individual boundary adaptations.
This change does not claim a complete Linux Unicode or standard wchar library.

## ELF64 transport v1

`tools/k3-linux-cc --k3-object-format=elf -c ...` produces an actual ELF64
relocatable container. K3O remains the default outside the native kernel flag
profile. The native linker accepts mixed K3O/ELF inputs and applies actual native
relocations before emitting the existing version-3 executable image.

The format uses ELFCLASS64 and little-endian octets only at this external file
boundary. It does not change target C types or turn the ISA into a binary CPU.
EM_NONE and private flags `0x4b330001`, together with a mandatory `.note.k3.abi`,
identify this experimental transport without borrowing another ISA's machine ID.
There is no assigned EM_K3 value or finalized Linux module ABI here.

| Section | Meaning |
|---|---|
| `.k3.words` | Native balanced word values, serialized as signed little-endian int64 values |
| `.symtab`, `.strtab` | Defined local/global symbols, undefined references and a native section symbol |
| `.rela.k3.words` | Explicit native ABS27/BASE27/REL17/WRAP27 relocations, private type IDs 1/2/3/4 |
| `.note.k3.abi` | Version 1, 27 trits, eight serialization octets per word, native ternary alignment and t27-word-v1 tag |
| `.shstrtab` | ELF section names |

Symbol values and relocation sites are serialization-octet offsets, exactly
8 times their native word offsets. Relocation addends remain signed native word
counts. The reader converts these explicit units before linking; it never guesses
addresses from numeric data. Native alignment remains a power of three, separate
from the ELF container's octet alignment. Full native pointer encodings survive
linking across the signed representation cut.

The current word section is unclassified transport data with no allocation or
execution flags. It is not an executable ELF image, separate text/data/bss layout,
ELF loader contract or W^X policy. Symbol extents/type metadata, independent kernel
sections, debug data, archives and linker scripts remain incomplete.

The parser requires the native ABI note and validates identity, file/section
bounds, overlaps, symbol bindings, names, relocation sites and native ranges.
Limits include 32 MiB file size, 65,536 native words and 131,072 relocations.
Malformed objects fail before publication of a linked image. Tests compare
K3O/ELF executable bytes, inspect real readelf output and execute real relocations.

## Upstream module-tool evidence

The actual upstream scripts/mod Makefile builds an ELF transport `empty.o` from
the unchanged upstream empty.c via the real Kbuild object rule. The unchanged
host `mk_elfconfig` consumes it and generates:

```
#define KERNEL_ELFCLASS ELFCLASS64
```

This describes ELF metadata widths for host tooling, not the target word width.
The same tool rejects K3O JSON input. No synthetic elfconfig header is supplied.
The existing `native-kbuild-test` / `native-kbuild-debug` targets exercise this
step and record the real subsequent modpost build status separately.

Full modpost is not yet built. The isolated module-tool probe reaches the
upstream device-table includes, where the native architecture still lacks
`asm/types.h`. Its host modpost.o compilation and actual mk_elfconfig run pass;
these do not establish a complete modpost executable or kernel module ABI.
Native constant-input assembly and real Kbuild offset-marker extraction now
pass separately, using unchanged upstream linux/kbuild.h and actual native
layouts. Top-level ARCH=k3 defconfig passes; the recorded prepare attempt now
fails at unsupported `-fno-builtin-wcslen`.

Signed and pointer wrapping are implemented in the native ternary domain;
see [overflow and offset code generation](19-overflow-offset-codegen.md).
No failed stage is reported as a kernel build or boot.
