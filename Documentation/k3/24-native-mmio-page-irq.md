<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Native MMIO, page geometry and IRQ contexts

This stage preserves T27 registers, native scalar ranges, the full 3^27 word
namespace and 729-word pages. It implements reference primitives and advances
actual upstream compilation. It does not complete Linux prepare or boot.

## MMIO and mapping

`asm/io.h` uses native declarations; historical host code lives in a guarded
host header. Native word reads/writes use volatile loads/stores and compiler
barriers on the sequential cacheless reference CPU. Accesses still pass through
the VM's real translation, permissions and physical-device dispatch.

`ioremap` creates actual ASID-0 supervisor R/W mappings, without X or USER.
A bounded pool has nine slots of nine pages starting at 387420489. Counts and
pointer increments are native words. Requests preserve physical page offsets,
check the full physical namespace and return null for zero/oversized/exhausted
requests. MAP rejects occupied pages; partial failures roll back only newly
created mappings. `iounmap` releases those mappings and detects unknown pointers.
IRQ masking serializes staging/table changes. Callers must preserve ownership
and avoid external remapping throughout each mapping's lifetime. Kernel code
must execute in ASID 0; other contexts trap rather than receiving unusable maps.

`ioremap_page_range` and `vmap_page_range` actually map aligned ranges, return
negative errors and roll back partial failures. The current per-call limit is
81 pages. I/O ranges reject executable/user protections; vmap allows supervisor
R/W/X combinations. Exclusive end addresses must be representable and greater
than the start. Length-based APIs and leaf mapping can address the final page.
The native selector prevents Linux's NOMMU success-without-mapping fallback.

`readb/readw/readl` and their writes are explicit single-register interoperability
boundaries for 8/16/32-bit device values. Each operation transfers one native
cell and checks the numeric format range. These return native scalars, not
aliases of Linux binary-field aggregates. Binary64 needs an explicit codec;
port I/O is absent from the ISA. Unsupported interfaces fail compilation.

## Geometry and native descriptors

PFN conversion divides/multiplies by 729. Page alignment and general alignment
use division/remainder, with checked overflow at the namespace boundary.
Rounding beyond the final representable address traps. PFN_UP may return the
representable one-past page count; converting that count to a physical address
rejects. No binary PAGE_MASK, PAGE_SHIFT or fabricated BITS_PER_LONG is supplied.

Allocation orders are ternary: the smallest order whose 3^order pages cover
the requested words. The 32805-word fragment cache needs order four, not a
binary order. Native fragment metadata uses word-sized offsets/counts and
separate address/order/pfmemalloc fields, rather than spare address tag bits.
An address already uses every native word representation.

A native leaf descriptor contains PFN*729 + 16 + protection; zero is absent.
Protections are explicit reference-control protocol values. Construction and
application validate ranges; application creates real mappings and rejects
occupied destinations. The root descriptor identifies an ASID. This is not
an implemented Linux software page-table walker. CONFIG_MMU and unwired Linux
MM-context lifecycle calls reject explicitly. No fake pgd-present result,
identity ioremap or successful context-switch stub supplies missing integration.

## IRQ and preemption state

Eight hardware IRQ lines are distinct from syscall/fault exception reasons.
The controller's binary pending-mask protocol is explicitly decoded into native
0/1-trit flags. Tests cover all 256 protocol masks and a real pending timer IRQ.

Preemption state has numeric 8+8+4+4-trit counter fields. Extraction uses division
and remainder, and updates validate each field before storing so carries cannot
corrupt neighboring counters. Softirq serving state retains the arithmetic
odd/even convention. Rescheduling lives in the native thread flag cell.

A real bootstrap context starts with count one; a binding interface selects
per-thread state. The Linux task-switch path must eventually wire that binding.
Nonpreemptive single-executor configurations are supported, including optional
preemption counting. Unsupported SMP, preemptive/RT/notifier configurations
reject. IRQ-state preservation and need-resched changes are real operations.
Unexpected IRQ acknowledgement traps. A timer test enters a real handler,
observes hardirq context, restores the count and returns using ERET.

Cache maintenance uses compiler barriers because this reference executor has
no data/instruction cache or write buffer. A native executable is modified and
re-executed to check actual instruction-fetch coherence. This does not specify
future RTL caches or claim W^X protection.

## Binary-assumption audit

| Site | Native treatment |
|---|---|
| asm/io identity casts/host storage | Real native maps and device accesses |
| PFN/page masks and shifts | Checked arithmetic in word units |
| Fragment encoded addresses | Separate native metadata fields |
| Preempt/IRQ masks | Numeric ternary counters and explicit controller codec |
| sizeof-based integer limits | Native symmetric 9/18/27-trit bounds |
| size overflow/saturation | Real modulo-3^27 results and checked size functions |
| swab binary scalar shifts | Validated external-octet codecs and reused upstream array loops |
| Unconditional little-endian UAPI | Removed; no binary CPU byte order asserted |
| Linux MM lifecycle stubs | Explicit unsupported-operation diagnostics |

The compiler supplies native integer-bound queries and nominal type-identity
queries, including top-level qualifier handling. This is not a claim of complete
GNU/ISO C type compatibility. Checked overflow currently supports natural-word
operands/storage; signed, mixed and narrow generic overflow calls reject. Size
saturation preserves Linux's SIZE_MAX sentinel rules. Multiword C long long
limits are not invented. Public codec/alignment declarations retain the syscall
license exception; native userspace/runtime integration remains incomplete.

External fields keep their octet representation. Swapping validates 2/4/8-octet
inputs before writing and permits overlapping spans. Upstream swab-array loops
execute with the native in-place helpers. Aggregate value-returning conversions
still reject instead of masquerading as native scalar conversions.

## Real upstream result

Eighteen actual architecture/runtime objects build through configured upstream
Kbuild. The exact objects link into a guest that validates native MMIO, PFNs,
alignment, fragments, counters, size overflow, external swab arrays and the
previous division/signal/uaccess/49 atomic-pair checks at two placements.
The dedicated geometry suite additionally covers mapping rollback/exhaustion,
permissions, frame reclamation, full namespace boundaries, 32 counter vectors,
49 size operand pairs, actual IRQ entry and instruction-fetch coherence.

Actual prepare and vmlinux still fail. With the false little-endian selection
removed, upstream perf_event binary bitfields explicitly report unknown byte
order. Several generic headers still assume BITS_PER_LONG. Value-returning
binary aggregates, bitfield layouts, more GNU C interfaces and genuine Linux
MM/entry integration remain missing. rq-offsets.s is not generated or fabricated.
Do not define binary bitfield endianness just to silence the failure. The next
work must specify explicit external-field handling or actual aggregate support,
then continue from the real compiler/include failures. No kernel boot is claimed.

Follow-up: [native perf fields and allocation metadata](25-native-perf-wire.md)
resolves the perf UAPI endianness failure with explicit octet fields and codecs.
It also adapts page/GFP/hash metadata and bitmap scans. The current actual
rq-offsets blocker is binary complement/word sizing in linux/bitmap.h; prepare,
vmlinux and boot remain incomplete. The preceding failure description records
the state at the MMIO stage, rather than the latest build boundary.
