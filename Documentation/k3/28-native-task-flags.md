<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Native task flags and scheduler metadata

Patch 0022 changes the native `task_struct::flags` field to
`struct k3_task_flags`: two native words holding 27 and five Boolean trits.
All 32 upstream positions remain, including the three reserved positions.
The second word's unused tail is zero. Invalid digit 2 or nonzero tail digits
trap. No binary32 scalar alias or aggregate value calling convention is used.

`PF_*` names denote immutable two-word mask objects. Callers pass their
addresses to explicit test/set/clear/copy/restore interfaces. Old scalar reads,
assignments and mask combinations fail type checking. This deliberately exposes
unported callers instead of silently dropping high flags. The selected sched.h,
allocation scopes and signal/job-control header paths use these interfaces;
the rest of the kernel caller audit is still incomplete.

The current target is UP. Reads and compound updates save and restore real IRQ
state so interrupt observers cannot see one updated cell and one old cell.
Owner, ptrace and fork serialization rules remain necessary. SMP configurations
are rejected explicitly; NMI safety is not claimed. A real instruction-timer
regression fails against the pre-protection implementation and passes with the
protected implementation. Its unprotected control forces an interrupt between
two stores, proving that the observer can detect a torn update.

Whole-set snapshots use explicit two-word outputs. Single-flag allocation scopes
use validated opaque 0/1 tokens, preserving nested scopes and unrelated flags.
No-notify scopes separately preserve the previous flag value. GFP context reads
one coherent snapshot before applying native Boolean-trit masks. Thread-info
remains four words with its existing one-word TIF flags and preemption layout;
existing atomics and native offsets are not changed.

Patch 0025 separates job-control flags from the numeric stop signal. It retains
position 27 in the second word rather than evaluating an out-of-range shift in
one native word. The complete record has three words. General signal/job-control
provider bodies and other kernel consumers still require adaptation.

Task-state flags use native trit positions. Reporting ordinals and the
`RSDTtXZPI` table retain upstream meanings, including idle and frozen/RT-lock
reporting. The native table has explicit word extent and private global storage;
static-local and inferred-array compiler support is not pretended. The actual
stateless reporting bodies from the patched upstream header execute with the
real native bitops through Kbuild. This component proof does not compile the
complete `task_struct` declaration or execute the scheduler.

Patch 0023 exposes explicit binary-record interoperability for the upstream
fixed LFSR/LCG seed/state/output sequence. Native C shifts and lattice operators
are not reused as binary operations. Python integer oracles check serialized
seeds, state transitions and output octets against the upstream formulas.
These deterministic format helpers are not the native kernel RNG provider,
and do not generate or credit entropy. Legacy value calls, once initialization
and native byte adapters remain diagnosed as unsupported.

Patch 0024 gives external octet records the native ABI's one-word alignment.
It also replaces RCU's binary `~0L` callback sentinel with a real distinct
function identity. No address is reserved or assumed invalid in the full
3^27 namespace. Accidental invocation of the marker traps. This does not
implement RCU grace periods or the RCU callback lifecycle.

## Actual integration limits

Configured Kbuild builds 27 closed architecture/runtime objects plus the
separate RNG adapter. Exact-object guest checks retain all previous atomic,
bitmap, MMIO, page, signal and user-copy assertions and add task flags, scope
restoration, reporting and fixed-record PRNG checks at two address placements.

Initial-task constants use a checked constant record initializer covering all
32 positions. Fork clears its combined privilege/worker/idle/affinity mask as
one protected operation. Fork, kthread and selected scheduler header queries
use explicit mask pointers. Other source consumers remain open; full fork and
scheduler execution are not verified.

Actual rq-offsets, prepare and vmlinux remain unsuccessful. Maple Boolean flag
metadata and height have a native representation; tagged pointers, alignment
and full RCU traversal remain open. [Native time](31-native-time.md) replaces the
binary timestamp limits. Panic declarations now parse with their function
attributes. The [native log length and CPU time records](32-native-printk-sched.md)
now parse. Full task layout remains blocked during header compilation.
No reduced task_struct or fabricated offsets are supplied. Actual upstream RNG
provider compilation still requires generated rq-offsets.h; its real provider
link remains unresolved. No complete kernel build, start_kernel or Linux boot
is claimed. See [native Maple metadata](29-native-maple-metadata.md).
