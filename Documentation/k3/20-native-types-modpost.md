<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Native architecture types and module-tool prerequisites

The T27 word/address/calling convention remains unchanged. Native `short` is
18 trits: signed range `[-193710244,193710244]`, unsigned range
`[0,387420488]`. Both occupy one word cell. Conversions reduce modulo 3^18;
both promote to signed 27-trit int. Constants, storage, casts, increments,
arguments and return values use this model. No binary 16-bit short is introduced.
The driver reports native short metadata and preserves native wchar_t.

`-fno-builtin-wcslen` describes the backend's actual behavior: ordinary external
native calls, with no special wcslen lowering. A separately compiled wcslen
implementation processes a non-BMP native wide string in guest execution.
The option and default mode emit identical objects for the caller.

## Architecture headers

- `asm/types.h` and its UAPI counterpart separate native 9/18/27-trit arithmetic
  types from fixed binary interoperability fields. `__k3_s54` and `__k3_u54`
  describe two-limb native storage only; scalar arithmetic, long long and an
  aggregate calling convention are not implemented. Signed limbs are balanced;
  unsigned limbs are natural radix-3^27 values.
- `__u8/__u16/__u32/__u64` and signed counterparts are explicit aggregates of
  1/2/4/8 octet cells. They are not native C scalar aliases. Canonical binary
  value storage uses least-significant octets first; signed fields retain
  external two's-complement patterns. Direct scalar arithmetic rejects. Endian
  aliases from generic UAPI are not yet a completed endian-conversion API.
- `k3/binary.h` supplies checked codecs between octet cells in either external
  order and low32/high32 mathematical values held in two native cells. Existing
  binary64 helpers can operate on those explicit limbs. Out-of-range octets,
  widths, order flags and values reject before output changes. These codecs do
  not pack native C objects directly into an external file or network layout.
- Native POSIX counts, IDs and address-sized types use native cells. Large
  offsets/time values currently have aggregate native storage only. The generic
  type patch keeps physical/DMA addresses full-width native values, rather than
  binary field aggregates, and specifies 27 trit flags per fd-set cell. Full
  POSIX/syscall/descriptor operations remain incomplete.
- Native READ_ONCE/WRITE_ONCE use volatile single-word accesses. Wider objects
  reject. They are not memory barriers or atomic multiword operations.

The frontend accepts aggregate/field `packed` and `aligned(1)` layout attributes
because native storage already has no inter-field padding and one-word
alignment. Other attributes and larger alignments reject. Resource bounds now
allow 2,048 literal strings and 256 aggregates; these are host compiler limits,
not address-space limits.

## Actual upstream evidence

The pinned Linux 6.18.67 probe uses actual scripts/Makefile.build rules, the
native backend, unchanged devicetable-offsets.c and upstream sed-offsets.
It produces all **219** device-table size/offset markers, checks 14 selected
layouts independently, and builds all four host modpost objects plus the real
modpost executable. The earlier ten native compiler-structure markers still
pass. Guest execution exercises actual PCI/USB/DMI/input structures, full native
driver-data values, native input trit flags and native physical/DMA type sizes.
Dependency rebuild and patch reversal checks remain enabled.

The UUID patch moves actual upstream layout declarations and UUID size constants
into a shared dependency-light header, preserving attribution and definitions.
The native device-layout patch uses separate DMI cells, native input trit arrays
and word alignment. Other targets retain their binary layouts. These native
layouts require corresponding runtime subsystem and host module-reader work;
they are not compatible with unadapted file2alias binary field decoding.

Therefore building modpost is a prerequisite milestone, not complete module
support. An explicit upstream modpost patch rejects experimental EM_NONE K3
transport v1 before normal section/device-table interpretation. The probe runs
the real executable against real native ELF and checks that diagnostic. Native
ELF sections, symbol extents, module metadata, relocation semantics and native
device-table readers remain unfinished. No module acceptance is claimed.

Native diagnostics and sectioned ELF v2 now advance top-level prepare through
the real module-tool prerequisites to kernel/bounds.s. The current blocker is
the legacy architecture bitops header, not -Wall. See
[diagnostics and sections](21-native-diagnostics-sections.md) for current evidence.
There is still no completed upstream kernel build, start_kernel, native Linux
userspace or systemd boot.
