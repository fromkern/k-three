<!-- SPDX-License-Identifier: EUPL-1.2 -->
# klibc foundations

klibc is original Trinitas runtime code for the native T27 word-storage ABI.
It has no mandatory standard headers, libc, allocator, kernel calls or hardware
access. The portable core is separately compilable with k3cc. Host tests use
ordinary host C only for independent reference verification.

## Memory and strings

`tr_memcpy`, `tr_memmove`, `tr_memset`, `tr_memcmp` operate on **character cells**.
On native T27 each character occupies a full logical word and retains the native
signed nine-trit range. Host reference character cells follow host C's character
type; these host storage units are not a native serialization format.

Objects and scalar fields must not be serialized by copying their host byte
representations. All memory functions require valid caller-owned buffers of the
requested extent; memcpy additionally requires non-overlap. Memmove detects
backward overlap using pointer equality rather than ordering unrelated host C
pointers, and copies in the safe direction. Integer lengths are checked against
the nonnegative T27 domain where an error can be represented. Comparisons and
unbounded string APIs have the usual valid-object/terminator preconditions.

The checked string-copy API leaves output unchanged on insufficient capacity.
Decimal parsing accepts an optional sign and digits only, rejects overflow before
multiplication/addition, and leaves the result unchanged on errors. Formatting
supports the full symmetric signed T27 range, including -3812798742493, without
binary-width truncation. No native shifts or binary masks are used.

## Arena allocation

The allocator uses an explicitly supplied `long` cell array and 64 fixed block
records. It requires no heap syscall or binary alignment convention. Each scalar
long is one native word; a host long array is a reference representation with
its host element stride. Metadata remains separate from user storage.

First-fit allocation splits blocks when metadata permits. Free checks exact
allocation identity, rejects interior pointers and double free, and coalesces
adjacent free blocks. Allocation returns null for invalid/zero requests, storage
exhaustion or metadata exhaustion; existing allocations are preserved. The
available counter reports free storage and may remain positive when all split
metadata records are occupied. `tr_calloc` checks multiplication against the T27
maximum, then zeros allocated scalar cells. `tr_realloc` preserves the previous
allocation on failure, copies scalar cells when moved, and frees on size zero.
It does not grow in place, provide arbitrary over-alignment, detect use after
free, or reserve physical memory. The caller must initialize each arena once
with real valid storage and must not corrupt its metadata.

## I/O and native startup

`struct tr_io` carries read/write callbacks and an opaque platform context.
Descriptors and counts are native-domain longs; short I/O and negative callback
errors remain observable. Wrappers reject oversized callback results, and
write-all stops on errors or zero progress. Character-to-external-octet conversion
belongs in an explicit platform adapter. Library statuses `TR_E*` are abstract
library values, **not Linux errno numbers or a guessed syscall ABI**.

`tr_native_io` clears the callbacks and returns `-TR_ENOSYS`: the upstream native
Linux process/descriptor ABI is not established. It does not claim that reads or
writes succeeded, issue host VM traps, or access MMIO. Real native syscall bindings
remain blocked until kernel entry registers, error rules, descriptor operations,
character/buffer sizes and native UAPI layouts have been agreed and verified.

Startup is an explicit caller-supplied argc/argv/envp record. Validation checks
bounded counts and terminators; getenv reads this validated immutable environment
and compares full names before '='. Valid storage extents remain the caller's
responsibility. A native Linux `_start`, executable loader stack contract, exit
operation, TLS/errno convention and signal-safe libc are not yet implemented.
The VM harness relies on the toolchain's existing standalone main startup and
is not a Linux executable startup proof.

## Verification

`tests/test_klibc.c` covers strings and overlapping moves, exact/insufficient
buffer bounds, symmetric T27 decimal endpoints/overflow, allocation splitting,
coalescing, invalid frees, metadata and storage exhaustion, calloc/realloc,
short/invalid/no-progress I/O, unavailable native transport and startup/env rules.
`tests/native_klibc.c` provides a freestanding return42 harness, including native
character endpoints ±9841. The unified Trinitas test runner records actual
compiler/assembler/linker/VM execution separately from host tests.
