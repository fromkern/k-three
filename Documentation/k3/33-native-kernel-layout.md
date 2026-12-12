<!-- SPDX-License-Identifier: EUPL-1.2 -->
# T27 kernel layouts and timekeeping

The reference build uses Linux 6.18.67, one executor, 27-trit addressable
cells, 729-cell pages and a 6561-cell kernel stack. Patches 0037 through
0061 apply to private copies. Run the following commands from the repository
root with an unmodified upstream source directory and a new work directory.

```sh
python3 linux/scripts/probe-native-kernel.py --upstream "$LINUX_SOURCE" --workdir "$WORK"
python3 tests/test_kernel_prepare.py --workdir "$WORK"
python3 tests/test_native_kbuild.py --upstream "$LINUX_SOURCE" --output "$WORK-modpost"
```

The first command currently exits 2. Run the other probes independently.
Inspect `kernel-report.json` for each target and `verified-stages.json` for
VM results. The latter covers a closed group of 37 objects linked with
test entry points at two addresses. A standalone `lib/find_bit.o` imports
the bounded RNG sampler. Its entropy provider remains unresolved.

## Compiler and interfaces

- Sectioned compilations retain prototype and aggregate metadata across
  lexer windows. Field storage is shared within the existing translation
  unit budget. Direct calls snapshot by-value records, including results
  from statement expressions. Block-scope record literals and assignments
  evaluate their operands even for empty UP lock records.
- The compiler selects typed C11 generic associations and infers initialized
  GNU automatic locals. Cleanup callbacks run in reverse declaration order
  on scope exit and control transfers. A cleanup becomes active after its
  initializer. Direct switch cases require braces around cleanup locals.
- Native integer parsing uses one or two cells. Explicit octet records
  retain their own range checks. Kbuild compiles upstream lib/kstrtox.c.
  Formatting and remaining callers of long long still need migration.

## Scheduler and memory

Kbuild parses the complete upstream task type with COMPILE_OFFSETS.
Task flags use two cells, job control uses three and scheduler deadline
flags retain one. Guest checks exercise both task flag words and verify
that clearing a reschedule request leaves the pending signal flag set.
The current model shares the normal and lazy reschedule trit.

The MM probe compiles the upstream page, folio, page-table descriptor
and mm_struct layouts. Separate mapping IDs, mapping counts and flag
storage preserve the folio and descriptor offset assertions. An encoded
page batch entry has two cells for the full address or count and logical
flags. The batch capacity uses the entry size. Actual TLB gather, swap,
slab and reverse mapping code still need compilation and execution.

Fork inheritance selects flags from two parent bitmap words under local
IRQ exclusion. Tests cover MDWE inheritance, dumpable modes and all 512
external filter values. The command line and proc file convert the numeric
filter at their boundaries. The generic fork and proc paths remain unbuilt.
Multiword atomics and per-CPU updates require stable supervisor storage,
one executor and no NMI readers.

## Time and ordering

Deadline order interprets modular differences above half of 3^54 as
negative. The odd modulus has no exactly opposite timestamp. The 100 Hz
tick conversions use the existing 54-trit division and product helpers.
Timeout conversion rounds up. Elapsed nanosecond conversion rounds down.
The guest checks negative ktime, wraparound and native timex layout.
The low nine trits of the instruction counter wrap every 19683 instructions.
They carry no entropy guarantee. Tick delivery, clocksource registration,
wide jiffies publication and NTP discipline still require integration.

Sequence counters skip the final even residue to preserve parity at wrap.
Tiny SRCU uses complete four-phase cycles. The guest tests rollover,
retry, bank selection, cookies and notifier error round trips. The actual
grace-period worker and callback lifecycle remain unverified.

## Build boundary

The first reported failure in rq-offsets, prepare and vmlinux is the
binary complement in sigdelset. The existing native signal set stores
64 flags in three cells. Its high cell has ten valid trits. Set operations,
signal classification and priority selection must include signals above
27. A binary width macro would select incompatible generic paths.

Other work includes workqueue encoding, Maple node tags and allocation
alignment, RCU traversal, wide futex identifiers and entropy acquisition.
The host modpost build does not validate a native kernel link or module
ingestion. No kernel image has reached start_kernel.
