# Native perf fields and allocation metadata

The T27 CPU has no binary C bitfield endianness. Patch 0016 adapts the actual
Linux perf UAPI to the existing fixed-width octet record types, without defining
`__LITTLE_ENDIAN_BITFIELD`, `__BIG_ENDIAN_BITFIELD` or a binary CPU ABI.
This is a field-layout and interoperability boundary, not a working perf PMU.

## Implemented

`perf_event_attr.k3_flags`, `perf_branch_entry.k3_info`, mmap capabilities and
memory-source values retain canonical external octet storage. Named field
positions and widths live in `uapi/asm/k3_perf.h`. Pointer codecs get/put fields
of 1..32 binary bits, including fields crossing octets; `any` handles 1..64.
They validate every record octet and the complete span before changing outputs.
Reserved 58-bit values support `any`, not narrowing to a native scalar.
Buffers and output pointers must be valid, backed and stable. These routines
provide no seqlock snapshot or concurrent record publication protocol.

Negative binary64 callchain context markers use explicitly named native
`K3_PERF_CONTEXT_*` identifiers plus encode/decode functions. Their eight octets
match the upstream signed binary wire values. Direct legacy scalar markers,
64-bit transaction masks and `PERF_MEM_S` reject with diagnostics. Protocol mask
constants use mathematical powers of two, not T27 shifts. The few combined UAPI
constants use disjoint sums; unported runtime binary mask operations still
require explicit adaptation.

Perf ioctl numbers encode direction, payload size, type and ordinal using
arithmetic. Payload sizes remain **native logical storage units**: a pointer or
ordinary C int occupies one word. Fixed-width binary record types occupy their
explicit octet-cell counts. These numbers do not promise binary Linux ioctl
compatibility. The rest of the native ioctl subsystem is not completed here.

The compiler now accepts a final flexible array member after named storage in
a struct. It contributes no prefix storage and retains the actual element
stride and offset. Union/first/non-final flexible members, standalone incomplete
arrays and `sizeof` of the incomplete member remain rejected. Aggregate field
capacity is bounded at 128, with overflow diagnostics preserved.

Patch 0017 selects native allocation helpers for the single-node NORMAL/MOVABLE
profile: 27 logical flag cells per word, a zone flag in trit 26, numeric GFP zone
and migration decisions, and real page-zone updates. Unsupported NUMA, sparse
memory, DMA/highmem/device zones and other metadata layouts reject explicitly.
The hash multiplies modulo 3^27 by 2912719054739 and selects high trits. Its index
width is 0..27 trits. It does not implement a binary hash64 or folded pointer ABI.

Patch 0018 selects scans over logical 0/1-trit bitmaps, including AND, ANDNOT, OR,
nth, triple-map and reverse scans. The shared upstream wrap and iteration
helpers remain in place. Little-endian scan entry points read **external octet
buffers**, independently of CPU representation. Visited non-octet cells trap;
visited invalid logical flag digits also trap. Clump8 and random-bit selection
are not implemented. The common `linux/bitmap.h` operations still need native
adaptation; scan support alone does not complete that subsystem.

Assembler, linker, ELF transport and image readers now share a bounded image
capacity of 531441 words (3^12), increased from 65536. Large CLI buffers avoid
host stack allocation. This tool resource limit does not constrain the 3^27
architectural address namespace. Tests execute an entry beyond the old limit
in both halves of that namespace and retain over-capacity rejection checks.

## Verified state and limits

The actual pinned Linux 6.18.67 Kbuild rules compile perf UAPI declarations,
real bounds/architecture offsets and 21 architecture/runtime objects. The exact
built objects link and execute native perf, allocation, bitmap scan, MMIO,
IRQ, division and uaccess checks at two addresses, including the upper address
half. Independent Python oracles cover cross-octet fields, binary64 markers,
ternary hashes and logical scan results. No host target objects are substituted.

`kernel/sched/rq-offsets.s` and full `make prepare` remain incomplete. After the
perf endian and page/GFP/hash preprocessing errors were resolved, the actual
build advanced through `linux/find.h` and reached binary complement/word-size
assumptions in `linux/bitmap.h`. Other common headers still use `BITS_PER_LONG`.
No native `vmlinux`, `start_kernel()`, kernel boot, initramfs or Linux userspace
has been demonstrated. `CONFIG_PERF_EVENTS` deliberately rejects because the
native field codecs do not implement PMU event execution.

Next: adapt common bitmap operations with native logical-tail semantics and
real tests, audit the remaining common word-size consumers, then rerun actual
rq-offsets, prepare and vmlinux. Do not introduce a fake binary word width to
pass preprocessing.

Follow-up: [native Linux bitmaps](26-native-linux-bitmaps.md) implements the
bitmap operations and storage boundary described above. The actual configured
probe now compiles 22 architecture/runtime objects; the next rq-offsets failure
is in the binary random helpers. Prepare and boot remain incomplete.
