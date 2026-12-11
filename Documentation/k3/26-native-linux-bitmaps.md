<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Native Linux bitmaps

Patch 0019 selects a native `linux/bitmap.h` implementation for T27. Each
unsigned-long word holds 27 logical Boolean flags, represented by natural
trit digits 0 and 1. This differs from the separate three-state balanced
allocator map in `linux/native/lib/bitmap.c`. No binary word width or CPU
endianness is defined.

`bitmap_size` and `BITS_TO_LONGS` count native storage words. Quotient/remainder
rounding avoids overflow at 3^27-1; runtime arguments are evaluated once. Mask
constants use native powers of three and remain integer constant expressions.
Native shifts plus a floor correction replace costly general division in flag
indexing. The upper half of the natural-word domain never narrows to signed.

## Operations

The architecture library implements zero/fill, copy and extension, Boolean
operations and predicates, weight, range updates, shifts, cuts, replacement,
scatter/gather, remap/onto/fold, packed reads/writes and free-region searches.
Queries and size-bounded scans/iteration ignore unused tail digits, including digit 2. Source digits consumed
as Boolean flags must be 0 or 1; a consumed digit 2 traps. Raw copies, ignored
tails and overwritten/discarded source positions are not blanket-validated. Operations that produce a bounded result
clear unused tail digits. Fill and plain copy cover complete storage words,
matching the upstream interface's documented whole-word behavior.

Exact destination/source aliases work for core operations and shifts. Shifts
traverse in an order that preserves unread source positions. Cut supports the
upstream contract for partial overlaps by moving words before cutting in place.
Other partial buffer overlaps trap before writes. Scatter/gather require distinct destination
buffers. Remap/onto/fold retain upstream's unchanged-result behavior when the
destination equals the source. Buffers must be valid, backed and stable; writers
require caller serialization. These routines do not provide SMP atomics or a
transactional guarantee when a later active digit is invalid.

Packed `bitmap_read`/`bitmap_write` values hold up to 27 native Boolean trits.
The explicitly sized `get_value8`/`set_value8` interface converts eight logical
flags to/from a binary octet value; set ignores higher numeric bits, matching
the upstream field-write contract. Array32/64 conversions use the existing
fixed-width `__u32`/`__u64` octet records, not native arithmetic aliases or pointer
reinterpretation as unsigned-long arrays. They validate inputs before modifying
outputs and clear record tails. By-value binary64 initialization remains rejected
because the compiler does not implement that aggregate calling convention.

Free-region `order` and alignment-mask interfaces retain their upstream numeric
powers-of-two meanings, implemented with checked arithmetic. These count logical
flags; they do not specify CPU words, bytes, physical page geometry or a binary
ABI. Physical pages remain 729 native words. Overflow and invalid masks trap;
region allocation retains the documented busy/out-of-space error results.

## Integration and remaining work

The generic `lib/bitmap.c` allocation and managed-allocation bodies remain
unchanged and use the corrected native word counts. Architecture code supplies
the bitmap operators and external record codecs instead of duplicate generic
binary implementations. This does not complete Linux slab/MM integration.

The native public header includes the actual shared upstream find/iteration
helpers. Their native definitions use ordinary static inline linkage with real
out-of-line bodies. Forced inlining remains unsupported by the compiler. GNU
scope-cleanup registration is not provided by the native bitmap selector; it
requires genuine compiler cleanup support. No cleanup attribute is accepted as
a no-op, and no allocator or entropy provider is mocked for these tests.

The configured Linux 6.18.67 Kbuild probe compiles 22 architecture/runtime
objects. A verifier including the real `linux/bitmap.h` links those exact objects
and checks native storage, ranges, aliases, packed values and binary-record
round trips at two addresses, including the upper natural address half.
Independent Python Boolean-list oracles cover the broader operation set.

Actual rq-offsets and prepare still fail. The next captured failure is the
binary `u32`/`u64` random helper code in `linux/random.h`, including `~0U` and
binary multiply/shift assumptions. A native randomness interface must preserve
its source and range contracts; binary-format values and native entropy words
must be distinguished. Remaining `BITS_PER_LONG` consumers also need review.
No upstream vmlinux or Linux boot is claimed.
