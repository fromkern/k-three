<!-- SPDX-License-Identifier: EUPL-1.2 -->
# T27 kernel layouts and timekeeping

The reference build uses Linux 6.18.67, one executor, 27-trit addressable
cells, 729-cell pages and a 6561-cell kernel stack. The probe applies
its ordered patch set to private copies. Run the following commands from the repository
root with an unmodified upstream source directory and a new work directory.

```sh
python3 linux/scripts/probe-native-kernel.py --upstream "$LINUX_SOURCE" --workdir "$WORK"
python3 tests/test_kernel_prepare.py --workdir "$WORK"
python3 tests/test_native_kbuild.py --upstream "$LINUX_SOURCE" --output "$WORK-modpost"
python3 linux/scripts/audit-native-link.py --workdir "$WORK" --build
```

Use `--config boot_defconfig` on the first command for the minimal build.
The probe exits nonzero while the kernel and RNG targets fail. Run the
remaining commands in order, even when the probe fails. Keep each Kbuild
job on the same output directory sequential to avoid races on dependency
files. The link audit asks Kbuild for a selected set of production objects
and writes section sizes, missing objects, symbol providers and unresolved
imports to `boot-link.json`. It attempts a native link at cell 1594323 and
returns failure for incomplete inputs. Omit `--build` to inspect existing
objects in `boot-link-inspect.json` without replacing the build report.
The audit does not supply providers or build a complete kernel.
Inspect `kernel-report.json` for each target and `verified-stages.json` for
VM results. The guest links 37 configured objects with additional Kbuild objects,
including `process.o`, `cmdline.o` and test entry points, at two addresses. A standalone `lib/find_bit.o` imports
the bounded RNG sampler. Its entropy provider remains unresolved.

## Compiler and interfaces

- Sectioned objects carry weak function bindings through the assembler,
  ELF symbols and final relocation. A strong definition overrides a weak
  one in either link order. An unresolved weak function address is zero.
  Weak data definitions remain unsupported.
- The compiler frees temporary statement expression code after staging
  each function. Forced-inline templates survive for later callers.
  Parameter arrays with an omitted outer bound decay to pointers while
  retaining the element stride.

- Sectioned compilations retain prototype and aggregate metadata across
  lexer windows. Field storage is shared within the existing translation
  unit budget. Direct and indirect calls snapshot by-value records, including results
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

Both configurations generate bounds, architecture offsets and scheduler
offsets and complete `make prepare` with syscall warnings. The full scheduler
and the offsets translation unit share runqueue definitions. The guest
checks the generated offset against the actual field and reads it back.
Embedding a work item changes the offset because the UP implementation
keeps its owner in a separate cell. Tests cover publication under IRQ
exclusion, all 16 colors and the maximum disable depth. Worker lifetimes
and concurrent SMP access remain open.

The guest exercises all 64 signal positions, 41 capabilities, rate-limit
resets and POSIX clock IDs. The clock API keeps eight numeric selectors
per owner at the syscall boundary. Native arithmetic checks the signed
range before constructing an ID. The rate-limit test checks the release
flag, missed count, budget and saved IRQ state.

Radix iteration uses a 27-slot chunk. The ordinal of a mark is decoded
separately from the tagged and contiguous flags. Tests cover the last slot,
holes and retry. The full tree implementation still needs a native port.

The uevent sequence uses a 54-trit atomic counter and formats decimal
text after publication. The guest checks the external unsigned 64-bit
maximum, wrap to zero and a read without increment. The actual netlink
and sysfs paths have yet to execute.

Kbuild also compiles `arch/k3/kernel/setup.o` against Linux console
declarations. The UART test runs the counted write callback separately at
both VM addresses. It covers embedded NULs, octet 255 and replacement of
out-of-range characters. Registration through the real printk subsystem,
memory discovery and execution of `setup_arch()` remain unverified.

## Boot path and verification limits

Kbuild produces upstream `init/init_task.o` and `mm/init-mm.o`. The native
linker places the four-cell initial thread record at a multiple of 6561
and reserves the remainder of that stack. The supervisor entry loads its
upper boundary, installs the vector, then calls `k3_boot_start`. The
scheduler object imports `start_kernel`, which is still unresolved.
The binding test runs separately. No full scheduler startup has run.

The trap frame has a seven-cell register prefix and one saved privilege
cell. Guest tests exercise a supervisor breakpoint, hardware IRQ 0 with
an observer and `ERET`. A dedicated vector exercises user signal frames.
Linux generic IRQ routing, user syscall dispatch and signal delivery have
not executed. The typed syscall entry points still require Linux providers.

The assembler and ELF transport preserve `.init.rodata` and trailing
`.init.setup` sections. The native linker collects private three-cell
parameter records in input order and relocates their string and function
addresses. General GNU linker scripts and archive linking are still open.
Large zero-fill arrays use the existing image capacity. Designated sparse
arrays store explicit values in the existing initializer pool.

The upstream printk ring buffer compiles with native sequence arithmetic.
Register diagnostics in `traps.o` import `_printk` and `panic`. Neither
the complete logging subsystem nor the early console registration path
has executed. The minimal profile also builds `init/noinitramfs.o` and
checks the rootfs initcall section and relocation.

File and VMA flags use distinct two-cell types. File descriptor references
keep their full address separate from the release and position-lock flags.
The cache selector uses powers of three, with nine-cell minimum alignment
and a 2187-cell largest bucket. Allocator initialization, filesystem
operations and the RNG provider remain open. Host modpost validates its
build and the object transport only. No kernel image has reached
`start_kernel()`.
