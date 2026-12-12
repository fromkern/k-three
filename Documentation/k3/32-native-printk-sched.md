<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Native log geometry, scheduling and compiler interfaces

The Linux 6.18.67 overlay applies patches 0031 through 0036 to isolated
sources. The following contracts are exercised independently of a kernel boot.

## Log storage

The Kconfig minimum of 2^17 characters selects 3^11 native cells. At 27
cells per descriptor this gives 6561 descriptors. The low 25 trits of
a state word carry a cyclic ID. The upper two carry one of four states.
Block positions advance in multiples of three, leaving residues 1 and 2
for special records. Configured sizes and command-line sizes are rounded
up after checking the request limit. The geometry tests cover wrap and
state extraction. Concurrent publication, sequence fields, large static
buffers and remaining log consumers still need integration.

## Scheduler and pointers

- Thread flag readers use the active thread-info binding and a single
  ordered-width read. The two-word task flag record has separate UP IRQ
  protection. Multiword snapshots require caller synchronization.
- User, system and runtime counters each occupy two natural T27 cells.
  The adjustment helper uses the 108-trit product and wide division,
  filters stale samples and clamps both counters against previous values.
  It reports overflow before writing either result. Tick writers, CPU
  timers and the full scheduler have yet to run.
- Error pointers use interior addresses of a private 4097-cell array.
  Indices 1 through 4095 encode negative errno values. Zero maps to null.
  Preserve the array with the kernel image and never dereference a token.
  Integer syscall results retain signed errno values. Check the type before
  a cast erases the distinction. Foreign address spaces and untyped casts
  require a caller audit.
- On the sequential VM, release and acquire pair a compiler barrier with
  one native store or load. The list publication tests cover single
  evaluation, pointer fields and rejection of multiword objects.

## Native C calls and formats

A direct fixed-arity call returning a complete nonempty record reserves
caller frame storage. The caller pushes its address before arguments.
The first four scalar arguments retain r0, r1, r2 and r4. The fifth starts
at entry SP + 2. The hidden address follows the last stack argument at
entry SP + 2 + max(arity - 4, 0). The callee copies the result there.
The caller pops that address after argument cleanup. The copy test places
a source across the balanced address cut. Indirect and variadic record
returns and by-value record arguments remain unsupported.

Forced inline expansion gives generated labels a private prefix per use
and routes early returns to a local frame restore. Recursive expansion,
inline assembly in templates and taking a template address are rejected.
The Linux driver enables one-cell void pointer offsets in GNU C modes.
_THIS_IP_ uses a relocated local instruction label.

Hex formatting consumes a checked numeric octet in 0..255. Pass the
octets[0] field of a wire u8 explicitly. A wider native character outside
this range traps. Both cases are exercised over all 256 values. Other
hex conversion functions and callers still require validation.

## Build boundary

Kbuild reaches the kstrtoull declaration in linux/kstrtox.h while compiling
rq-offsets. Native long long still needs a multiword contract. Retain
separate conversion paths for native 27/54-trit integers and fixed-format
octet records. Check syntax, overflow, base detection, newline handling and
unchanged outputs on failure before migrating string conversion callers.
