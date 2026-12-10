# Linux bring-up report — 2026-12-10

Upstream Linux has **not** built or booted on K-THREE. The completed 27-trit
memory architecture is recorded separately in MEMORY_ARCHITECTURE_REPORT.md.
The subsequent bring-up work adds real guest MMU control, trusted trap stacks,
a working supervisor/user firmware example, and reproducible upstream probes.
It does not establish an Arch Linux port.

## Verified baseline

The chosen source baseline is the official Linux **6.18.67** archive, pinned in
`linux/upstream.json`. SHA-256:

```
5101aecb9198c8153f6915b5f5186333b8e5f01b7f19ae465f39c14dc3a0a54c
```

It matches the [kernel.org checksum list](https://cdn.kernel.org/pub/linux/kernel/v6.x/sha256sums.asc)
retrieved over HTTPS. The PGP signature has **not** been verified. The installed
`/usr/src/linux` is a 7.3.6-arch1 headers/build tree without `init/main.c` or
`kernel/fork.c`; it is not the upstream source used for these probes. Downloaded
sources and generated objects remain in scratch storage, outside the repository.

Host tools observed: GCC 16.2.1, Clang/LLD 23.1.5, Python 3.14.10. Installed Clang
has no K3 backend; `clang --target=k3-unknown-linux-gnu` rejects the target triple.
The existing `k3cc` cannot compile the required unsigned-type/bit-operator probe.
There is no verified K3 GNU C compiler, GNU/ELF object ABI or ELF machine
assignment in the repository. The later experimental K3O native object/linker
work below does not satisfy those GNU toolchain requirements. Defining `__K3__`
on host GCC does not create a native target.
Linux's [LLVM build documentation](https://docs.kernel.org/kbuild/llvm.html)
requires a supported target backend; `LLVM=1` alone cannot supply a new ISA.

## Actual upstream results

| Operation on real 6.18.67 sources | Observed result |
|---|---|
| Export overlay and `git apply --check`, then apply | Passed; source files preserved byte for byte |
| `make ... ARCH=k3 defconfig` | Passed; host Kconfig tools generated `.config` |
| Original `make ... ARCH=k3 prepare` with host GCC | Failed in `kernel/bounds.c`: barrier redefinition, missing `smp_load_acquire`, host `stdbool.h` unavailable under kernel `-nostdinc` |
| Current `make ... ARCH=k3 prepare` with host GCC | Rejected early: unsupported compiler target `x86_64-pc-linux-gnu` |
| Kernel link, kernel boot, init process, userspace, distribution | Not reached |

The original overlay manufactured `__K3__` through Kbuild flags and could create
x86 objects labeled as K3 work. Those flags are removed. The new architecture
check requires a `k3-*` compiler target and a native `__K3__` predefined macro.
It permits configuration/cleanup operations with host tools. Passing this
identity check would still not certify the compiler ABI or a working port.

The overlay still contains simulator C sources and incompatible headers. The
compiler guard deliberately exposes the first real blocker; it does not fix or
hide the later compilation errors. No successful `prepare`, `vmlinux`, or boot
is claimed. The historical checked-in patch remains a stale 9-trit artifact.
The exporter now writes an explicitly experimental RFC to `build/`, with actual
Git blob hashes, deterministic contents and no automatically asserted sign-off.

## Reproduction

Install GCC, GNU Make, Git, Python 3.12+, flex, bison and the usual Linux host
build prerequisites. Obtain the archive from the URL in `linux/upstream.json`.
The probe verifies its pinned digest before writing any output:

```sh
python3 linux/scripts/probe-upstream.py \
  --archive /tmp/k3-linux-upstream/linux-6.18.67.tar.xz \
  --workdir /tmp/k3-new-upstream-probe
```

`--workdir` must not exist. Extraction needs several GiB of scratch storage.
The script uses safe tar extraction, copies the local architecture overlay,
runs real upstream Makefiles, and writes stage logs plus `report.json`. It exits
nonzero for a failed build stage. `--configure-only` runs just `defconfig`;
`--cc /path/to/compiler` supplies a target compiler executable. This tool never
downloads files or edits installed kernel sources.

```sh
python3 linux/scripts/generate-patch.py -o build/k3-architecture.patch
python3 tests/test_linux_tools.py
```

Four Python integration tests pass: actual Git patch round trip, final-line /
CRLF / Unicode / empty-file preservation, host compiler rejection even with
`-D__K3__`, and checksum rejection before output writes. They do not substitute
for the separate real-source probes above. They run in `make test` and
`make debug`. The ordinary simulator remains covered by its existing tests.

## Implemented architectural prerequisites

The optional [supervisor control device](Documentation/k3/12-supervisor-control.md)
is accessible through ordinary privileged LOAD/STORE. It provides map/unmap,
permissions, ASID management, fault/trap state and validated user entry. Physical
alias checks prevent users from reaching it through a different virtual mapping.
The underlying implementation remains a host-managed reference MMU, not RTL.

User traps and IRQs can switch r7 to a configured supervisor-only stack before
software saves registers. ERET restores user PC, ASID, mode, IRQ mask and r7.
Separate-ASID regressions verify this even when the user's stack is unmapped.
IRQ entry reports reason 6 and its line number; explicit traps report reason 5.

`examples/supervisor_boot.s` runs actual K3 instructions to map a user page,
protect kernel code and stack, enter user mode, print `K3` through kernel UART
handling, and exit with register 42. This is a firmware bring-up test, **not Linux**.
Release and ASan/UBSan/leak suites passed: 1,094,005 C checks across ten suites,
185 shell groups, plus 2,453 independent arithmetic vectors / 29,436 comparisons.
See the supervisor-control specification for the checkpoint's exact scope.
`examples/demand_page.s` also handles a real unmapped user LOAD by mapping a
zero page to a distinct physical address, then retries the faulting instruction
with ERET and verifies the subsequent data write/read. No host page-fault handler
supplies that mapping.

The per-VM MMIO instruction timer now produces periodic IRQ 0 without host
callbacks or explicit guest trigger commands. `examples/timer_preempt.s`
preempts an infinite user loop, preserves its registers through the supervisor
handler and stops after five IRQs with verified user progress. The reference
clock counts fetched K3 instructions, including handler instructions; it is
not milliseconds, a calibrated wall-clock timer or an upstream clockevent driver.
The 6006/6007 semantics and compatibility changes are documented in
[peripherals](Documentation/k3/04-mmio-peripherals.md). Reset clears timer state,
and separate VMs cannot alter each other's interval/countdown.

`examples/process_switch.s` supplies an actual cooperative guest context switch
between ASIDs 1 and 2. Their code/data/stack VAs match; data and stack physical
pages differ. Protected task records store all registers, PC, SP and ASID.
The kernel writes the selected return ASID/PC/SP, restores the general registers
and executes ERET. Both tasks verify their registers and private data/stack
markers after yielding, then exit once each. Saved-ASID writes require an active
context and an existing non-reserved space, which cannot be dropped before ERET.
This is a firmware scheduler prerequisite, not the Linux scheduler or Linux fork.

`runtime/u32.s` now supplies twelve native software binary-integer operations
on the existing ternary ISA: bitwise AND/OR/XOR/NOT, wrapping add/subtract/
multiply, logical shifts, CLZ, unsigned divide and remainder. The routines use
word registers and do not change the existing C data model. Python checks
2,912 native boundary/random vectors plus stack balance against independent
binary arithmetic in release and sanitizer runs. This gives a future compiler
lowering pass actual arithmetic primitives; k3cc does not yet lower C unsigned
types or bit operators into them. See [runtime ABI](runtime/README.md).
It now exposes them through checked `__builtin_k3_u32_*` calls when supplied
`--u32-runtime PATH`. The compiler embeds the library on use and preserves its
frame/link across nested calls. `examples/binary_runtime.c` exercises all twelve
operations and a five-argument call at high image/stack addresses, returning 42
with its stack restored. This is explicit intrinsic integration, not standard
unsigned C typing or a Linux-compatible data model. Compiler input-size/NUL and
runtime/output I/O failures are now checked rather than silently accepted.

## Required decisions and engineering work

1. **C data model — native ternary selected.** The user chose the ternary ABI
   with generic Linux adaptations. The implemented t27-word-v1 profile retains
   27-trit int values and word pointers/storage, and now makes sizeof/alignment/
   offsetof agree with actual object word layout. The old tryte-count sizeof
   results were inconsistent and are a documented source-compatibility change.
   A separate binary32 GNU experiment was archived outside the repository; it
   is not the selected kernel ABI. See the
   [native T27 decision](Documentation/k3/13-native-linux-abi.md) for implemented
   metadata and outstanding character/unsigned/wide/GNU C requirements.
2. **Address units and Linux pages.** ISA LOAD/STORE addresses words, with three
   9-trit trytes per word. Linux PAGE_SHIFT and masks assume powers of two in C
   byte units. A 729-word reference page cannot be defined by a binary shift.
   Mapping adjacent 4096-byte Linux pages directly to 729-word protection units
   also creates shared boundary units; an MMU bridge must address permissions,
   not merely rename PAGE_SIZE. An initial NOMMU kernel is another explicit
   choice, not evidence that the VM lacks an MMU.
3. **Native compiler and object tools.** GNU C frontend, integer legalization,
   register allocation, calling convention, intrinsics, inline assembly,
   relocation/linking, debug/object formats and full compiler-runtime integration
   are missing. Explicit unsigned-32 and two-limb binary64 helpers now exist;
   signed/native-wider legalization
   and a frontend/backend ABI integration remain necessary.
   Ternary SHL/SHR multiply/divide by three; they do not implement binary shifts.
   The current image format v3 is a VM executable container, not ELF.
4. **Kernel architecture layer.** Replace host `stdio`/VM dependencies, custom
   scheduler/procfs substitutions and placeholder entry code with real upstream
   interfaces. Define boot parameters, native entry, pt_regs, context switching,
   syscall numbering, exception recovery, IRQ controller, timer/clocksource,
   uaccess and memory initialization. Keep simulation tests separate.
5. **Boot and userspace.** Link a real kernel, reach `start_kernel`, initialize
   the scheduler/VFS/console and execute a real init process. Then port a libc,
   userspace executable loader, shell, build/package tools and required syscalls.
   Arch Linux packaging is downstream of those milestones.

These are material blockers to a complete Linux or distribution port. Boot
banners, host-built simulation objects and many small commits do not resolve
them. Work is local; no push or history rewrite is part of this effort.

## Final clean validation

`make clean`, `make -j4 test`, and `make -j4 debug` were run from the final
source state. Both configurations passed without compiler warnings, ASan/UBSan
errors or leak reports. Test summaries:

| C suite | Checks |
|---|---:|
| ternary | 938,340 |
| VM | 14,212 |
| memory | 271 (12 explicit cases) |
| supervisor control | 285 |
| ISA | 137 |
| packed words | 140,257 |
| syscalls | 175 |
| images | 127 |
| I/O | 150 |
| Linux host simulation | 138 |
| Total | 1,094,092 |

Shell groups at the earlier validation checkpoint: assembler 23, extended
assembler 19, examples 14, debugger 38, Forth 4, compiler 69, full-width
memory/firmware tools 18: **185 total**. Subsequent label-growth regressions add
two extended assembler groups (21 there / 187 overall).
The later function-declaration/output-preservation regressions raise compiler
groups to 82 and the shell total to 200.
The four Linux-tooling Python cases and independent arithmetic oracle
(2,453 vectors / 29,436 comparisons) also passed in both configurations.
The native unsigned-32 runtime separately passed 2,912 vectors across twelve
operations and checked stack balance after every batch in both configurations.
The unasserted programs under `tests/kernel` remain excluded from these counts.

The upper-address memory demo executed at PC 7625597484985 with one backed
frame, 20,040 dynamic bytes and a 5,096-byte VM object: 25,136 accounted bytes.
This excludes allocator overhead, the process runtime, tools and global device
state; it is not process RSS. Historical memory-checkpoint measurements remain
in MEMORY_ARCHITECTURE_REPORT.md. Fresh standalone sanitizer builds of the
memory and control tests also passed using an initially absent BUILD directory.
Their order-only directory prerequisites prevent parallel first-build races.

Local logs are saved under `build/validation/` (generated/ignored). Successful
test counts establish the tested reference behavior; upstream `prepare` remains
blocked as described above and no kernel boot is asserted.

Assembler integration also exposed two confirmed tooling bugs: absolute include
paths were prefixed by the caller directory (and long paths were truncated),
and oversized quoted operands could stop the tokenizer from consuming input.
Includes now preserve absolute and nested relative paths; tokenization rejects
oversized/unclosed operands while always advancing. Quoted directives reject
trailing text and embedded-NUL include paths, and source lines beyond 1023 bytes
are rejected explicitly. Seven added regression groups cover long/space/nested
paths, prompt failures, and an exact 1023-byte final line without LF. The native
runtime oracle now uses an absolute include from a separate temporary directory.

The native T27 choice also exposed and fixed scalar/aggregate ABI tooling bugs:
sizeof now reports storage words, local aggregate addresses use the field base,
and address-of pointer elements/fields computes the pointed address. Nine new
compiler groups cover layout metadata, native word aliases/prototypes, string
sizes, full-range values, invalid metadata queries and assembly library entry.
No selected native GNU C compiler, upstream kernel link or boot is claimed.

Native common-code work now includes actual T27 page/PFN/address/order helpers
in `linux/native/lib/page.c`, compiled through a host-preprocessing-only wrapper
and the native word backend. The independent guest oracle passed 2,192 vectors /
21,920 value comparisons, ABI/storage markers, stack balance and two failed-build
output-preservation cases in both configurations. These replace the purposes of
PFN_DOWN/PFN_PHYS/PAGE_ALIGN/get_order with 729-word/3-way formulas; they are not
wired into upstream Kbuild yet. See [native components](linux/native/README.md).

Native packed maps now store 27 balanced-trit cells per word. Their independent
cell-array model checks 566 cases / 10,754 values. A bounded three-way buddy
component allocates blocks of 3^order pages and merges all three free siblings;
its independent free-bin model checks 1,151 transitions / 4,604 results and 73
structural audits, including high PFNs, exhaustion and complete coalescence.
Both release and sanitizer runs pass. These are separate guest oracle counts,
not additions to the C assertion total above.

The native C integration harness in `linux/native/boot` also runs in both
configurations. It loads a separately linked native user image into ASID 1,
recovers its first data LOAD fault using a guest C handler and the native buddy,
and verifies the same faulting PC executes twice. Three physical PFNs beginning
at 10460352960 exceed UINT32_MAX and map near the top of the namespace. Exit
removes all three last aliases, restores backed-frame accounting and fully
coalesces the allocator. With the checked native word copy routine, the validated
result halts with r0=42 after 266,505 guest
instructions. Missing control hardware is rejected. This is not `start_kernel`,
a Linux syscall implementation or an upstream Linux boot.

The native memory/string adaptation adds checked word fill, overlapping move,
whole-word comparison and bounded string length. Its 288-case / 10,656-value
guest oracle covers address zero, above-UINT32 storage, the signed pointer cut
and the final architectural word. Copy direction uses logical address order;
traversal avoids raw signed pointer arithmetic. Namespace-invalid spans reject
before mutation; ordinary MMU faults still trap and do not promise atomic copy.

The native C scheduler prerequisite runs two separately isolated instances of
one native user image in ASIDs 1 and 2. Timer IRQs, rather than yield calls,
switch all user registers/PC/SP/ASID through protected C records and ERET.
The independent trace check observes 10 timer preemptions / 10 ASID transitions
before the first exit, two demand-fault retries, both arithmetic/private-counter
results, five-frame reclamation and complete buddy coalescence. Release and
sanitizer runs halt with r0=42 after 601,101 guest instructions. This is bounded
single-core round robin, not upstream Linux scheduling or a Linux kernel boot.

Separate native compilation now uses K3O v1 relocatable word objects and
`tools/k3ld.py`. The compiler optionally exports named functions/globals while
keeping generated labels, strings and division helpers local. The assembler
records full-width ABS27/BASE27 and branch REL17 relocations; the linker validates
metadata/ranges/exports and delegates packed v3 image encoding to the assembler.
Nine regression cases include three C units at four bases (including the signed
address cut and namespace end), fifth arguments, indirect calls, pointer data,
external branches, alignment and rejected/malformed objects. Both native C
kernel prerequisite harnesses now link page, map, buddy, memory and control
components as separate objects. Release and sanitizer configurations pass.
There are no ELF sections/relocations, GNU linker scripts, archives or GNU C
frontend, so this does not remove the upstream compiler/toolchain blocker.

An initial parallel sanitizer run hit the buddy oracle's 60-second timeout.
The allocator repeatedly scanned fully occupied prefixes. Six per-order lower
bounds now prune those prefixes and invalidate on free; the unchanged independent
oracle dropped from 39,768,914 to 12,206,305 guest instructions. Full sanitizer
validation then passed. No test cases, assertions or instruction budget were
removed to hide the failure.

A confirmed native-control wrapper bug ignored rejected register writes and
could execute a compound command using old ASID/flags. Replaying the old code
mapped ASID 1, then `unmap(-1, VA)` incorrectly succeeded and removed ASID 1's
mapping; the subsequent valid unmap failed. Checked writes now return device
status, and compound helpers stop at the first rejected stage. A 34-operation
native guest regression passes in release and sanitizer builds. Callers still
serialize shared staging registers against interrupts/other users.

Supervisor command 9 adds RAM-only translation queries for a selected ASID,
VA and nonempty R/W/X mask, optionally requiring USER access and the configured
user window. Exact physical addresses include the upper namespace boundary.
Physical devices reject through any alias; queries preserve PA on failure and
do not allocate backing, switch ASID or overwrite active trap/fault state.
The expanded host control suite passes 285 checks; the native C staging/query
regression passes 68 value comparisons in release and sanitizer configurations.

The native word uaccess reference preflights complete kernel/user ranges through
RAM-only translation queries, then copies page portions through a reserved,
privileged temporary alias. Its independent oracle passes 242 cases / 16,423
values, including cross-page/cut/end addresses, zero addresses, permission and
ASID rejection, two MMIO holes, occupied windows and two map-metadata quota
failures, with alias cleanup and backing-frame accounting. Both configurations
pass. The separately linked native C firmware now exercises a user-copy round
trip inside its real trap handler. This is not exception-table recovery or SMP
pinning: backing-allocation/mapping-change faults during transfer may still trap.

Binary64 protocol support now uses explicit [low32, high32] native cells rather
than a false unsigned-long-long typedef. Native C routines provide wrapping
arithmetic/multiply, bit operations, shifts, comparison, quotient/remainder and
eight-octet-cell little/big-endian codecs through the tested u32 runtime. A
33-bit multiply cross sum is normalized before u32 calls. The independent Python
oracle passes 240 vectors and boundary/rejection checks, 11,783 total returned
values, including actual high/cut/end buffers. The object suite now has ten
cases, including a separately linked binary64 consumer/page/runtime component.
Release and sanitizer configurations pass. GNU type legalization, signed binary64
and native wider balanced integers remain unimplemented.

The native compiler now records named function declarations/definitions and
checks call arities after the complete unit, preserving forward definitions and
recursion while rejecting conflicting prototypes, duplicate definitions,
undeclared calls and an invalid startup-main signature. This is word-count
validation, not complete C typing. Thirteen added shell groups bring compiler
coverage to 82 / shell coverage to 200. A second confirmed bug let parse failure
truncate the requested output; replaying the old compiler replaced a preserved
file with partial assembly. Staged code generation now preserves output on
syntax/semantic/runtime-read failure; actual final-output I/O errors remain
reported and may leave a partial file.

Local native-word atomics now mask/restore guest interrupts and preflight RAM
permissions/physical output aliasing. They wrap addition modulo 3^27, retain
protected updates under 601 actual timer IRQs and reject alias/device/readonly
and null targets. The independent test checks 177 vectors / 2,136 values; an
unprotected control loses 384,000 increments. This is single-executor local
serialization, not SMP/C11 atomics or a Linux memory model implementation.

The reproducible compiler inventory in tools/probe_kernel_compiler.py checks
17 feature probes tied to real upstream reference paths. Five native semantics
execute correctly and twelve frontend features reject; no kernel compilation is
asserted by these probes. Native word/pointer casts were implemented as the first
closed gap. Compiler coverage is 84 shell groups / 202 total shell groups.
The persistent resume record is LINUX_PROGRESS.md.

The next compiler checkpoint adds native static-function linkage without exporting
private helper symbols. Two separately compiled units reuse the same helper name
and execute correctly; conflicting linkage and called undefined static functions
reject. A lexer audit also found const/enum silently aliased to int; unsupported
semantics now reject explicitly. Compiler groups are 89 (207 shell groups), and
the object suite has eleven cases. The refreshed inventory has eighteen probes:
six native results verified and twelve frontend rejections. No Linux build or
boot is asserted by that inventory. Clean release validation passes; the matching
fresh sanitizer build is in progress.

## Latest clean checkpoint

The current source passed make clean, make -j4 test and make -j4 debug, both
with exit 0 and no compiler warnings or ASan/UBSan/leak errors. C checks total
1,094,092. Shell groups: assembler 23, extended assembler 21, examples 14,
debugger 38, Forth 4, compiler 89, memory tools 18: 207 total. Object/linker
cases: 11; Linux tooling cases: 4. Independent native/math oracles remain
separately counted above. Logs and code fingerprint are saved under
build/validation/. No upstream kernel build or boot is claimed.
