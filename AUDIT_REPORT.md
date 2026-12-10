# K-THREE technical audit and stabilization report

Historical baseline: the full-width memory work is documented in
[MEMORY_ARCHITECTURE_REPORT.md](MEMORY_ARCHITECTURE_REPORT.md).
The fixed-window findings below describe the earlier audit state.

Date: 2026-12-08 (Europe/Istanbul). Organization: KernLabs.
Audited HEAD: `a2cba2c`; all work remains local and uncommitted.

## Executive summary

The local repository implements an experimental **27-trit data and instruction
architecture**, with a deliberately smaller **6,561-word execution window**.
The migration was substantially present before this audit, but documentation,
protection checks, compiler behavior, binary decoding and memory accounting did
not consistently match it. The initial test suite passed despite confirmed bugs.

This pass repairs trap-context corruption, invalid ERET, two guest protection
bypasses, compiler array/call bugs, malformed binary acceptance, packed decoding,
Forth filename command injection and several build/test reliability problems.
It adds targeted regressions and an independent arbitrary-precision arithmetic
oracle. README, ISA, development guidance and all ten technical notes now describe
the verified implementation and its limitations.

The final clean release and sanitizer suites both pass: **1,086,866 C checks**,
**140 shell check groups**, and **2,453 arithmetic vectors / 29,436 comparisons**
in each configuration. These are check counts, not millions of distinct test
cases. No tested ASan, UBSan or leak-detection errors remain.

The reference VM/toolchain is suitable for a limited experimental demonstration
after human review. A completed Linux port, secure guest isolation, native
ternary electronics, installed FPGA memory and completed EUPL relicensing are
**not established**. Several confirmed limitations remain and are listed below.

## Scope, evidence and limits

The starting tree had 42 modified tracked files plus four untracked license
texts. Those changes were preserved. An initial binary Git diff was saved to
`/tmp/k3-initial.patch`; a reconstructed baseline in `/tmp/k3-audit-baseline`
was used to distinguish this pass from the pre-existing migration.

Repository inventory covered all 837 initially tracked files, uncommitted changes
and license texts. Review concentrated on all core modules, host tools, tests,
ABI/header definitions, system services, documentation and build rules. The Linux
assembly tree was inventoried structurally and its substantive/demo modules
inspected: **634 assembly files, 606 of eight lines or fewer**. Many explicitly
return a constant rather than implementing the named subsystem; SHA-256 update
and TCP connect are concrete examples. Short length alone is not proof of a stub.

The ten `tests/kernel/test_k3_*.c` programs only print PASS and contain no
assertions. They are not wired into make test, and are not counted as coverage.
Several tools/scripts similarly just print a title, including the ABI checker,
ELF translator and style linter. No static analyzer, theorem prover, upstream
Linux build, RTL simulation or physical FPGA validation was performed. This is a
repository-wide engineering audit with focused semantic testing, not exhaustive
proof of every input or attribution chain.

## Confirmed architectural specifications

| Property | Verified implementation |
|---|---|
| Radix / digits | Balanced base 3, -1/0/+1 |
| Word / registers | 27 trits, signed range ±3812798742493; eight registers |
| C storage | bt_word contains 27 int8_t trits; 27 host bytes on this host |
| Numeric conversions | int64_t; exact full multiplication uses 54 trits |
| Tryte | Nine trits, ±9841; three little-order trytes per word |
| Instructions | One 27-trit word, except LI plus a 27-trit literal |
| Encoding | Opcode 4 trits, A/B/C two each, signed immediate 17 |
| Implemented opcodes | 0..28; ERET=25, SETVEC=26, LDT=27, STT=28 |
| Immediate range | ±64570081; shifts restricted to 0..26 |
| Execution addresses | Word 0..6560, host uint16_t PC; extended PC unused |
| Ordinary memory | LOAD/STORE and host buffers use base word addresses |
| Tryte memory | LDT/STT and uint64_t host tryte APIs; a/3 word, a%3 slot |
| MMU | No paged MMU; inclusive user bounds plus host-managed banking |
| Exceptions | One saved PC/mode/IRQ-mask context; nested faults stop |
| Sparse banks | 8 copy-in/out slots × 729 words; IDs 0..5755599 |
| Extension ceiling | Declared 2^31 guest words; optional host allocation only |
| MMIO | Word base 6000; text VRAM 6030..6129 |
| Images | Text decimal .k3; binary .k3b v2, 20-byte little-endian header |
| Packed format | 54 bits/word; four words/27 bytes; trailing words seven bytes each |

VM overflow traps leave the destination unchanged. Arithmetic helper APIs return
wrapped low trits and carry/high trits. Right shifts round to nearest; compiler
division truncates toward zero. These are intentionally different operations.

A 2^29-word unpacked host pool is 13.5 GiB, and 2^31 words is 54 GiB, not the
previously claimed 4/16 GiB. The bank namespace contains 4,195,832,400 guest
words; a fully materialized bt_word backing store would be about 105.5 GiB,
before allocation overhead. None of these numbers describes installed FPGA RAM.

## Confirmed issues and disposition

Severity reflects practical impact in this trusted-program research environment.
“Fixed” means a local change plus appropriate checks, not a formal guarantee.

| ID | Severity | Evidence / impact | Disposition |
|---|---|---|---|
| A01 | High | Forth interpolated input filenames into system(); shell substitution could execute commands | Fixed: posix_spawnp argv, private REPL temporary directory, literal-filename regression |
| A02 | High | set_trap overwrote saved_pc/saved_mode during nested faults or IRQs | Fixed: explicit active context, IRQ masking, fail-stop nested faults, pending IRQ preservation |
| A03 | High | ERET accepted kernel execution without any saved context and always enabled IRQs | Fixed: require valid frame and restore saved IRQ mask |
| A04 | High | LI checked the opcode fetch bounds but not its literal's user bounds | Fixed: validate the literal fetch before reading it |
| A05 | High | LDT/STT narrowed a/3 to uint16_t before checking user bounds; word 65536 could alias word 0 | Fixed: wide checks and uint64_t tryte API |
| A06 | High | k3cc confused int a[1] with scalar/pointer storage; array initialization, indexing and decay were wrong | Fixed: explicit array identity in local/global symbols and initializers |
| A07 | High | CALL overwrote r5 holding argument five | Fixed: fifth argument stack slot, callee recovery, nested/recursive call regression |
| A08 | Medium | Local array decay added stale r0 as an index | Fixed: generate the base independently of prior expression values |
| A09 | High | Corrupt packed words were counted as successfully decoded; binary images could claim words with zero payload | Fixed: increment after validation; require exact word/payload size and successful decoding |
| A10 | Medium | Packed group decoding with capacity below four used trailing-word offsets | Fixed: decode a bounded prefix using group bit offsets |
| A11 | Medium | Binary headers used native struct layout/endianness, unchecked reserved/size fields and ignored entry points | Fixed: explicit little-endian fields, size/padding/trailing-data checks; VM/debugger/child loaders honor entry |
| A12 | Medium | Extension shadowed the base array for tryte/extended APIs while LOAD/fetch used base memory | Fixed: one shared base array, extension only beyond it |
| A13 | Medium | Failed extension allocation destroyed the old allocation; initialization eagerly touched every word | Fixed: allocate before replacement, check size multiplication, rely on zeroed allocation |
| A14 | Medium | Observer notifications and step return values could miss syscall/MMIO stops or notify stop on successful fault vectoring | Fixed: propagate callback status and notify stop only for stopped VM |
| A15 | Medium | Negative SYS_WRITE address could run an enormous loop and narrow to unrelated addresses | Fixed: reject invalid base/count before looping |
| A16 | Medium | Truncated/unterminated filesystem paths were accepted as another path | Fixed: require a terminating zero within the buffer and memory bounds |
| A17 | Medium | Long ternary assembly literals could overflow host signed long during parsing; compiler macro values could reach unsafe signed negation | Fixed: range/errno checks and rejection regressions |
| A18 | Medium | Parameter symbols were written before enforcing the five-parameter limit | Fixed: enforce limit before insertion |
| A19 | Medium | Several objects did not include header dependency files, allowing stale architecture layouts | Fixed: include all generated .d files; debug tool header prerequisites |
| A20 | Medium | Example tests inherited terminal input with no wall-clock bound; example assembly loop could hide an early failure | Fixed: EOF/fixed input, instruction budgets, timeout, and fail-fast assembly loop |
| A21 | Medium | Debug extended-assembler tests used the release VM implicitly | Fixed: pass the sanitized VM explicitly |
| A22 | Medium | 729-word PAGE_ALIGN used a binary bitmask; access_ok could overflow addr+len | Fixed: ternary arithmetic alignment and subtraction-based bounds |
| A23 | Medium | orig_r0 still used int32_t; uname identified a 9-trit target | Fixed: int64_t context field and 27-trit identity |
| A24 | Low | SYS_RANDOM used one rand() result over a 27-trit range, concentrating values near the negative limit | Fixed: generate all 27 digits; remains noncryptographic and implementation-dependent |
| A25 | Medium | Bank-switch allocation failure could discard live contents | Fixed: abort mapping change when backing allocation fails |
| A26 | Medium | SYS_EXEC mapped budget exhaustion (RUNNING=0) to apparent success | Fixed: return status 3; halt 0, trap 2 |
| A27 | Medium | Forth file execution always returned success after a guest trap/budget exhaustion | Fixed: propagate VM outcome; reject path truncation and invalid file sizing |
| A28 | Medium | README/ISA/developer docs advertised v0 widths, inconsistent ABI and completed or misleading system behavior | Fixed: synchronized architecture and limitations; synthetic boot banner no longer asserts measured performance or mounted root |

## Previously identified issues: verification results

- **README pointer contradiction:** the earlier contradiction was already absent
  from the supplied local README rewrite. That README still described 9-trit
  architecture and did not accurately explain actual pointer support. Pointer
  dereference/address-of/indexing exist; the new text describes their limits.
- **Single-element arrays:** confirmed and fixed, including global/local brace
  initialization, mutation and decay through function arguments.
- **Calling convention docs:** confirmed inconsistency, with an additional actual
  fifth-argument defect. The corrected ABI has r0/r1/r2/r4 plus a stack argument.
- **Reserved ERET/SETVEC:** not a current implementation defect. The baseline
  decoder and ISA table already assigned 25/26. Old-width/opcode-space claims
  elsewhere were stale; current docs explicitly reserve only 29..80.
- **Nested traps / context-free ERET:** both confirmed and fixed as A02/A03.
- **“4 GB FPGA Pool”:** misleading confirmed terminology/accounting; corrected to
  sparse guest banking with actual word counts and representation costs.
- **Host filesystem access:** confirmed intentional host functionality, retained
  and documented. It is not a guest filesystem sandbox.
- **Example hangs:** reproduced with an attached live terminal, not skipped.
  `timeout 2 build/k3vm -q -s 2000000 build/examples/k3os.k3` exited 124 while
  waiting for host input. The updated full example script passed all 14 groups
  with a terminal attached. The baseline passed when stdin was already EOF.

## Remaining confirmed issues and security limitations

| Severity | Issue / evidence | Consequence / next action |
|---|---|---|
| High | Default host file calls expose the invoking user's filesystem; child execution and global descriptors/banks are shared | Trusted programs only; isolation requires a separately designed host policy |
| High | User MMIO/DMA and host API accesses are not confined by VM user bounds; reset can restore kernel mode | Bounds are not a complete security model; define device privileges before isolation claims |
| High | Preliminary Linux dispatcher narrows some wide addresses before validation and uses nonstandard syscall layouts | Audit/redesign Linux ABI and user copying before treating it as executable untrusted userspace |
| High | Linux scheduler context omits active trap state; boot hook mutates through an observer const cast; duplicate task models coexist | Host tests are not a Linux boot test; unify state/entry model before integration |
| Medium | k3cc sizeof returns trytes but pointer arithmetic/storage use words; weak typing and incomplete arity/aggregate handling | Resolve ABI units and typing before C or Linux compatibility claims |
| Medium | Extended execution, LOAD/STORE and ext_pc are unimplemented; direct public arrays can bypass accessors | Keep extension experimental; design coherent executable addressing separately |
| Medium | Bank mappings/devices are process global and duplicate bank mappings are copy snapshots | Not per-process memory isolation or coherent shared mappings |
| Medium | Disk attach only records a path and SYNC does not persist data; ROMFS uses 16 words/sector vs RAM disk's 64 | Storage pipeline is incomplete; no mounted/persistent root filesystem claim |
| Medium | Timer interval is stored but not autonomously scheduled; IRQ_CTRL bit 8 overlaps mask and IRQ-7 clear semantics | Define hardware control ABI; instruction-driven hooks are not 100 Hz hardware |
| Medium | Signal default fatal handling targets current task rather than arbitrary requested PID; full handler/sigreturn delivery absent | Signal scaffolding is not POSIX process signaling |
| Medium | Forth output buffers can silently drop excess generated text; parser/stack limits and file-output collision behavior need further tests | Keep source size bounded; add explicit diagnostics before stronger robustness claims |
| Medium | include/k3libc.h bump allocator has no memory limit, free does not reclaim, and C strings/arrays have no bounds checks | Guest programs can corrupt code/stack and fault; not a complete libc |
| Medium | SYS_EXEC has no recursion/depth isolation and can exhaust host stack; host reads/sleeps can outlive instruction budgets | Trusted inputs and external wall-clock/process limits remain necessary |
| Medium | Historical Apache-to-EUPL ownership/import history is unverified | Do not announce completed relicensing or redistribute under a blanket EUPL-only claim |
| Low | Legacy two-tryte counters use independently wrapped limbs, with syscall wrap versus MMIO saturation | Documented; decide a single counter ABI before hardware |
| Low | Assembly numeric parsing uses host long; binary header tests currently run on little-endian x86_64 | 32-bit and big-endian portability not validated; current requirements say 64-bit Linux |

No runtime hangs, sanitizer findings or failing assertions were left hidden in
the tested configurations. These limitations are supported by code inspection,
but many unimplemented Linux paths have no meaningful behavioral tests.

### Suspected issues / verification still needed

Full upstream kernel compatibility, cross-host image interoperability, exhaustive
compiler lvalue/struct semantics, host allocation-failure recovery under real
memory pressure, and filesystem import provenance remain unverified. No general
performance, cryptographic randomness, formal correctness or physical ternary
hardware claims are justified. The arithmetic oracle checks broad full-width
samples and boundary vectors, not all possible 27-trit operand pairs.

## Exact build and test results

Environment: Linux x86_64; GCC `16.2.1 20260810`; GNU Make 4.4.1;
Python 3.14.10. Final commands, all successful:

```sh
make clean
make -j4
make test
make -j4 debug
```

Release flags: `-std=c11 -Wall -Wextra -Wpedantic -O2`.
Debug flags: `-O0 -g3 -fsanitize=address,undefined -fno-omit-frame-pointer`.
Runtime: `ASAN_OPTIONS=detect_leaks=1`,
`UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`.
Build warning count: **0** in both configurations.

| C suite executable | Baseline checks | Final release checks | Final sanitizer checks | Failures |
|---|---:|---:|---:|---:|
| test_ternary | 938340 | 938340 | 938340 | 0 |
| test_vm | 7588 | 7627 | 7627 | 0 |
| test_isa | 137 | 137 | 137 | 0 |
| test_packed | 140248 | 140257 | 140257 | 0 |
| test_syscall | 170 | 175 | 175 | 0 |
| test_image | 86 | 126 | 126 | 0 |
| test_io | 66 | 66 | 66 | 0 |
| test_linux | 133 | 138 | 138 | 0 |
| **Total** | **1086768** | **1086866** | **1086866** | **0** |

These totals are assertion/check evaluations inside **eight suite executables**,
including parameterized loops. They are not counts of independent test functions
or test programs. Shell runners separately report these successful check groups:

| Runner | Baseline | Final release | Final sanitizer | Failed |
|---|---:|---:|---:|---:|
| test_asm.sh | 23 | 23 | 23 | 0 |
| test_asm_extended.sh | 7 | 9 | 9 | 0 |
| test_examples.sh | 14 | 14 | 14 | 0 |
| test_dbg.sh | 38 | 38 | 38 | 0 |
| test_forth.sh | absent | 4 | 4 | 0 |
| test_c.sh | 46 | 52 | 52 | 0 |
| **Total groups** | **128** | **140** | **140** | **0** |

A shell group may make several assertions or inspect the same compiled program;
for example the compiler runner separately checks results and stack restoration.
No claim of 140 distinct programs is made.

The new Python oracle runs **2,453 input vectors** with **29,436 numeric
comparisons** per configuration. It uses modular arithmetic and arbitrary-size
products, independent of the C trit algorithms, covering add/subtract, carries,
54-trit product halves, shift overflow and rounding. Seed 2709 is deterministic.

The first sandboxed debug attempt terminated in LeakSanitizer with its explicit
“does not work under ptrace” diagnostic. The complete suite was then run outside
the ptrace sandbox with leak detection still enabled. No checks were disabled.
An intermediate test_io failure was traced to stale object layout after a header
change; rebuilding with complete dependency tracking resolved it. New compiler
regressions also exposed the separate array-decay defect before it was fixed.

The documented factorial and hello-C commands were exercised: factorial produced
r1=5040 and halted after 24 steps; hello_c printed 120 and halted after 303 steps.
Disassembly succeeded. Debugger interaction is covered by its 38 shell checks.
The suite assembles example/userspace demos and the custom assembly kernel image,
but does not compile all POSIX C sketches or establish an upstream kernel boot.

Logs are retained locally in `build/audit/{build,test,debug,baseline-test}.log`;
`make clean` removes them. The starting diff and focused pass diffs are retained
under /tmp and build/audit for this review, not committed as generated artifacts.

## License audit

The existing local root LICENSE was already replaced by EUPL-1.2 before this pass.
It and LICENSES/EUPL-1.2.txt are identical. LICENSES/Apache-2.0.txt is byte-identical
to HEAD's original root LICENSE, preserving the previous terms.

There are **74 source/build files** with SPDX notices: **70 GPL-2.0** and **four
GPL-2.0 WITH Linux-syscall-note**. The generated patch also embeds those notices.
No existing SPDX identifier or third-party copyright notice was removed or
replaced. GPL v2 and syscall exceptions are retained. Existing GPL-2.0 spelling
is left as-is rather than mechanically converted. License identifiers/texts were
checked against the [SPDX license list](https://spdx.org/licenses/).

Git history has two author identities (1,224 commits attributed to naevui and
one to Deniz Gözen at this HEAD). That is not proof of complete copyright
ownership or permission to relicense imported/derived material. Historical
unmarked core/tools/docs/assembly remain conservatively identified with prior
Apache provenance. The intended new-work default is EUPL-1.2; ownership/import
review must precede any final per-file historical transition. See
[LICENSES/README.md](LICENSES/README.md) for component treatment and text links.
The audit does not certify license compatibility of every combined distribution.

## Architectural decisions made and left open

This pass preserves 27-trit instructions, 17-trit immediates, the 6,561-word
execution limit and separate tryte operations already implemented locally.
It does not expand the ISA/address space to fit a desired Linux memory claim.

Three explicit stabilization decisions are now documented in ISA.md:

1. Use one valid exception frame and stop on nested synchronous faults, rather
   than inventing a nested trap stack or silently losing context.
2. Share the low base array between word and tryte accesses; extensions occupy
   addresses above it. This removes surprising hidden shadow memory.
3. Carry compiler argument five on the stack because CALL reserves r5 as target
   scratch; existing functions with fewer arguments keep their convention.

The v2 binary format now specifies little-endian serialization for reproducible
files; there is no compatible v1 image upgrade path. The changed public VM
layout/tryte function signatures require rebuilding all consumers. No stable
binary library ABI was promised.

Outstanding choices include executable address width, true MMU versus banking,
tryte versus word C pointers/sizeof, nested exception frames, device privileges,
per-VM services, coherent bank aliasing, disk attachment/sector format, counter
encoding, Linux register/syscall/process ABI, and FPGA representation/capacity.
These require design work and tests, not wider documentation claims.

## Readiness for Hacker News Show HN

**Conditional readiness for a research VM/toolchain demonstration; not ready as
a Linux port or FPGA hardware announcement.** The tested factorial/compiler/VM
path is reproducible and its architecture can now be explained accurately.
A suitable claim is “an experimental 27-trit balanced ternary VM and toolchain.”

Before submission, review this local patch, resolve or explicitly disclose the
licensing transition, and use the revised README's narrow feature claims.
Present Linux as preliminary scaffolding, FPGA/RTL as planned, and host file
access as trusted execution. Do not count placeholders or print-only PASS
programs as implemented subsystems. Security sandboxing, native ternary hardware,
Linux bootability, performance leadership and completed EUPL conversion should
not be implied. No commits, pushes, history rewrites or network publication
were performed during this audit.

## Files modified

The following lists distinguish this pass from the pre-existing migration.

### Changed during this audit

- `CLAUDE.md`
- `CONTRIBUTING.md`
- `Documentation/k3/01-architecture.md`
- `Documentation/k3/02-memory-map.md`
- `Documentation/k3/03-syscall-abi.md`
- `Documentation/k3/04-mmio-peripherals.md`
- `Documentation/k3/05-preemption-scheduler.md`
- `Documentation/k3/06-vfs-architecture.md`
- `Documentation/k3/07-userspace-init.md`
- `Documentation/k3/08-compiler-abi.md`
- `Documentation/k3/09-signal-subsystem.md`
- `Documentation/k3/10-upstream-patching.md`
- `ISA.md`
- `Makefile`
- `README.md`
- `core/image.c`
- `core/image.h`
- `core/io.h`
- `core/packed.c`
- `core/syscall.c`
- `core/syscall.h`
- `core/vm.c`
- `core/vm.h`
- `linux/arch/k3/Kconfig`
- `linux/arch/k3/include/asm/page.h`
- `linux/arch/k3/include/asm/ptrace.h`
- `linux/arch/k3/include/asm/uaccess.h`
- `linux/arch/k3/kernel/setup.c`
- `linux/arch/k3/kernel/sys_k3.c`
- `tests/test_asm_extended.sh`
- `tests/test_c.sh`
- `tests/test_examples.sh`
- `tests/test_image.c`
- `tests/test_linux.c`
- `tests/test_packed.c`
- `tests/test_syscall.c`
- `tests/test_vm.c`
- `tools/k3asm.c`
- `tools/k3cc.c`
- `tools/k3dbg.c`
- `tools/k3forth.c`
- `tools/k3vm.c`

### Added during this audit

- `AUDIT_REPORT.md`
- `LICENSES/README.md`
- `tests/math_probe.c`
- `tests/test_math_reference.py`
- `tests/test_forth.sh`

### Existing migration changes preserved without edits by this pass

- `LICENSE`
- `core/disasm.c`
- `core/io.c`
- `core/isa.c`
- `core/isa.h`
- `core/packed.h`
- `core/ternary.c`
- `core/ternary.h`
- `examples/c_os.c`
- `examples/factorial.s`
- `examples/overflow.s`
- `examples/syscall_demo.s`
- `include/k3libc.h`
- `linux/arch/k3/fs/procfs.c`
- `linux/arch/k3/include/asm/processor.h`
- `tests/test_asm.sh`
- `tests/test_dbg.sh`
- `tests/test_io.c`
- `tests/test_isa.c`
- `tests/test_ternary.c`

The four pre-existing untracked license texts in LICENSES/ were also preserved.
Build artifacts and local logs are ignored by Git. No commit was created.

## Native ABI follow-up

The initial audit table's sizeof-unit inconsistency has since been fixed under
`t27-word-v1`: scalar/pointer/character storage queries use one logical word,
matching allocation and indexing. Array/struct/field metadata and aggregate
address-of are checked by the expanded compiler suite. Weak typing, native
unsigned/wide semantics and GNU C compatibility remain unresolved. The selected
Linux direction uses native ternary common-code adaptations; actual native C
page, map, three-way buddy, memory, demand-paging and preemption components now
execute under the VM. They are not an upstream kernel boot. Native K3O objects
and a checked reference linker support separate prerequisite components; GNU C,
ELF/object integration and the actual upstream build remain blocked. Current
results and scope are recorded in LINUX_PORT_REPORT.md and linux/native/README.md.
