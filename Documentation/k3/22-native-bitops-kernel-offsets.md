<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Native Linux bit operations and kernel offset generation

## Logical flags on T27

`asm/bitops.h` now uses native declarations without stdint, stdbool or host VM
pointers in native preprocessing. Historical host simulation interfaces live
in separate host-only headers; they are excluded from target preprocessing.
One native word holds 27 logical flags as 0/1 trits. A set flag n has
weight 3^n; the all-set cell is 3812798742493. Trit 2 is invalid flag data and an
observed invalid digit traps. This representation is distinct from the native
allocator's three-state balanced bitmap and from binary wire-format bitmaps.

Set, clear, toggle and test-and-* operations preserve Linux's logical indexing
and previous-boolean return values. `__*` versions require caller serialization.
Atomic versions save/mask/restore local IRQ state around the actual read/modify/
write and require stable backed supervisor RAM and the reference control device.
There is no SMP implementation; CONFIG_SMP rejects. Acquire/unlock operations
preserve reference CPU/compiler ordering. Scans return logical trit positions;
`ffs`/`fls` return zero for a zero cell, while undefined zero/all-set low-level
scan cases trap. Full-word numeric bit patterns and binary protocol fields are
not reinterpreted as these flags.

The common bitops selector preserves original upstream code on other targets.
Native callers use explicit interfaces and native flag counts; no fabricated
BITS_PER_LONG value selects an incompatible binary fallback. Unported raw binary
mask code remains a compile-time integration problem.

Numeric `ilog2`, order_base_2 and power-of-two rounding retain mathematical base
2 over the full native natural-word domain. They are separate from flag scans:
fls(3^26) is 27, whereas ilog2(3^26) is 41. Unrepresentable rounding traps.
This arithmetic does not introduce a binary C or pointer ABI.

## IRQ, atomics and compiler support

The architecture IRQ interface now calls the actual native supervisor-control
primitives, rather than receiving a host k3_vm pointer. The native Linux atomic
facade supplies read/set, arithmetic/return/fetch, exchange/CAS/try-CAS and
conditional increment/test operations for one-word atomic_t/atomic_long_t.
Values wrap in the native symmetric modulo-3^27 domain. Ordering aliases are
conservatively strong on the single-executor model. Wider atomic64 operations
and a complete Linux atomic API remain unsupported; no host sync builtin or
multiword success stub supplies them.

Compiler barriers lower to an opaque ordered-emission NOP in the sequential
reference executor. The native compiler header defines the barrier before
upstream fallback selection, avoiding conflicting definitions. Builtin traps
emit an actual explicit trap and a non-returning trap loop. They are not HALT
success paths.

`__builtin_constant_p` probes supported integer constant expressions without
executing their operands. Invalid constant arithmetic is nonconstant in this
query; it remains an error in evaluated constant contexts. Constant ternary
conditions prune unselected emitted branches after normal syntax/type checking.
GNU empty aggregates now have actual zero storage. Incomplete types still
reject, and zero-extent pointer differences reject. A discovered assembler bug
was fixed: .space/.zero 0 now advance neither pass, so later symbols match actual
payload positions. No one-word dummy layout was substituted for empty locks.
The bounded compiler token pool is 65,536; tests retain output-preserving rejection
past that boundary and positive coverage past the former 16,384-token limit.

The driver infers .S/.s/.i input languages and applies preprocessing warnings in
the appropriate phase. Sectioned assembly requires actual section directives.

## Actual Kbuild evidence

Unchanged upstream kernel/bounds.c compiles to bounds.s and upstream sed-offsets
produces bounds.h. The existing bounds-generation guard now excludes only
unused page runtime diagnostic includes; runtime page-flags includes and enum
definitions remain intact. The minimal configuration yields 20 page flags, two
zones, and zero storage for the actual GNU empty UP spinlock type.

The new architecture asm-offsets.c computes offsets from actual native types.
The software frame is the seven words really pushed by entry.S/native boot
entry: r6 at offset 0 through r0 at offset 6. Saved PC/user SP/mode remain CPU
control-context state, not invented frame members. thread_info is four words;
the thread context is five words and page size is 729 words. Assembly consumes
the generated register offsets. The separate host-simulation diagnostic snapshot
retains its host storage in a guarded host-only branch; it is not the T27 ABI.
Legacy entry syscall dispatch remains a demonstration, not working Linux entry.

`probe-native-kernel.py` runs real configured upstream prepare and independent
Kbuild architecture-object recipes. Seven real sectioned native objects build:
bitops, math, irqflags, atomic_linux, native control/atomic, and entry. A guest
harness links these exact objects and validates 49 independent modular atomic
vectors, IRQ state, CAS updates, long values and flags at two placements. The
bitop suite additionally checks 80 independent update vectors, cross-word scans,
actual IRQ interleaving with an unprotected-loss control, invalid-digit traps,
numeric math, raw register frame access and zero-storage layouts.

Full prepare still exits 2 at kernel/sched/rq-offsets.s. Generic div64 explicitly
rejects the unimplemented wide-integer contract, and the legacy signal header
still includes host stdint. Its real logs are retained. Neither BITS_PER_LONG nor
a fabricated rq offset hides this failure. No completed upstream kernel build,
module acceptance, start_kernel, Linux userspace or boot is claimed.

```sh
python3 linux/scripts/probe-native-kernel.py \
  --upstream /path/to/linux-6.18.67 --workdir /tmp/new-k3-kernel-probe
python3 tests/test_kernel_prepare.py --workdir /tmp/new-k3-kernel-probe
```

The probe keeps the failed full-prepare exit even when the independent object
stages pass. The verifier reports those completed stages separately. Existing
atomic generated-header checks, regression assertions and sanitizer checks remain.
