<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Native randomness interfaces

Patch 0020 selects a native `linux/random.h` branch. Native unsigned words
retain the full domain `[0,3^27)`. Binary `u8/u16/u32/u64` remain explicit octet
records, not aliases for native arithmetic types. No ISA, pointer width,
729-word page geometry or T27 calling convention is changed.

## Distribution and boundaries

`get_random_long()` requests six canonical octets from the actual upstream
`k3_get_random_octets` provider boundary. Dropping five bits of the last octet gives a
uniform 43-bit candidate: every candidate has exactly 32 preimages. Values
at or above 3^27 are rejected before any overflowing native-word addition.
Simple reduction modulo 3^27 would introduce bias and is not used.

`k3_get_random_below(ceil)` rejects samples below `3^27 mod ceil` before
reduction. The threshold is computed as `((3^27-1) % ceil + 1) % ceil`, since
3^27 itself cannot be stored in one native unsigned word. Inclusive and
exclusive interval helpers preserve endpoint semantics, including the complete
native domain. Invalid or empty intervals trap.

Binary interoperability is explicit:

| Interface | Result/domain |
|---|---|
| `k3_get_random_u8/u16/u32/u64(out)` | Pointer to a fixed-width octet record |
| `k3_get_random_binary32_value()` | Numeric value in `[0,2^32)` stored in a native word |
| `k3_get_random_binary32_below/above/inclusive` | Unbiased binary32 interval boundary |
| `get_random_long_wait(out)` | Native word, after successful initialization wait |
| `k3_get_random_u32_wait/u64_wait(out)` | Binary record, after successful wait |

The binary32 rejection threshold is `2^32 mod ceil`; the power of two here
belongs to the explicitly named binary32 boundary. It does not describe CPU
arithmetic. Malformed input octets are diagnosed before outputs change.
Legacy by-value `get_random_u*` calls fail with a diagnostic directing callers
to native range operations or pointer codecs. Aggregate value ABI support is
not invented. Callers must first identify whether their range is native or
belongs to a binary format. For example the CFS bandwidth period is an s64
timekeeping value, so replacing its call with a native-word bound is incorrect
until timekeeping is adapted.

T27 v1 `sizeof` and raw buffer lengths count storage words. Therefore
`get_random_bytes(buf, len)` fills **all 27 trits of each storage cell**, using
`get_random_long`; filling only binary octets or narrow characters would leave
integer/pointer entropy incomplete. A narrow character view reduces a uniform
word modulo 3^9, with exactly 3^18 preimages per character value.
`k3_get_random_trytes` provides canonical unsigned-character values in
`[0,3^9)` when that explicit representation is required. It rejects the
unmatched 6487-value prefix of a uniform binary16 candidate, leaving three
complete copies of the 19683-value domain. No native byte or word is assigned
a binary8 arithmetic ABI. Binary record helpers use only the octet boundary.

## Entropy and integration status

The adapter calls the upstream cryptographic byte generator through the
explicitly renamed `k3_get_random_octets` entrypoint, plus `wait_for_random_bytes` and
`add_device_randomness`. There is no substitute provider, local deterministic
PRNG or invented entropy credit. The reference VM's xorshift MMIO device is
not a cryptographic entropy source. The distribution guarantees above assume
uniform provider output; arithmetic tests do not establish that assumption.
Porting upstream crypto and entropy accounting remains necessary, preserving
its binary cryptographic algorithm boundaries explicitly.

Typed wait wrappers leave outputs unchanged on failure. Generic
`get_random_bytes_wait` retains upstream's different behavior: it fills the
buffer even after an interrupted wait, returning the wait status. Ordinary
non-waiting calls do not imply that the RNG is initialized. Disabled latent
entropy handling still calls the real device-randomness mixing hook with zero
length. Latent entropy plugin and VM generation-ID configurations explicitly
fail until their integration is implemented.

The actual configured Kbuild probe compiles 23 closed architecture/runtime
objects and a separate RNG adapter object. The adapter's real provider link
fails; RNG runtime integration is not verified. A real Kbuild attempt at
`drivers/char/random.o` also fails because generated rq-offsets.h is still
missing. No header is fabricated to bypass that dependency. Tests execute pure candidate
conversion and rejection math at two address placements, including the upper
natural address half. The exact-object guest also retains all existing bitmap,
MMIO, IRQ, page, signal, atomic and user-copy checks.

Patch 0021 uses native Boolean trit positions for CSD/IRQ-work metadata. Its
constants and shared layout receive a separate compile-only check. Generic
word/pointer `xchg`, `cmpxchg` and `try_cmpxchg` now serialize through real IRQ
save/restore on the UP target; SMP and NMI safety are not claimed. Full IRQ-work
runtime integration remains incomplete.

Actual rq-offsets, prepare and vmlinux remain blocked. The captured next failure
is `current_restore_flags` in `linux/sched.h`: binary complement and per-task
flags require a coherent native layout. There are 29 active PF flags after
three reserved holes are removed; one word holds only 27 Boolean trits.
Dropping flags or mapping binary literals onto native lattice operators would
lose semantics. Multiword task flags and the task-state/reporting interfaces
need an explicit adaptation. No upstream kernel build or Linux boot is claimed.

The generic division regression also exposed an expensive native operation:
`shift_limb` recomputed `(M-digit)/3` with full long division five times per
quotient trit. Since `M=3*1270932914164+1` and the digit is 0..2, exact threshold
selection replaces that operation. Three constant assertions verify the
identity and invalid digits trap. Test vectors, instruction budgets and
subprocess timeouts are unchanged. Full test exits and any failed sanitizer
run remain recorded separately in the persistent progress document.

Follow-up: [native task flags](28-native-task-flags.md) replaces per-task scalar
masks and contributes to the closed Kbuild group, now 27 objects with native wide math. Maple flags/height are now native, while tagged pointers remain unported.
Native math64 arithmetic/header selection passes its former lexer failure;
prepare now encounters binary time64.h limits. Complete task-layout
compilation passes native variadic types and stops at unsupported function
attributes. The actual upstream RNG provider remains unlinked.
