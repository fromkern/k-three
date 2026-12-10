# Native upstream Linux progress

Primary objective: boot real upstream Linux natively on K-THREE and reach
`start_kernel()`, then initramfs/native userspace. No upstream kernel has built
or booted yet. Native prerequisite firmware, host simulations and banners are
not substitutes for this milestone. Do not push or manufacture commit counts.

## Architectural constraints

Preserve 27-trit words/registers/instructions, the full 3^27 word address space,
729-word pages and native T27 ABI. Reuse upstream subsystems and isolate
architecture changes wherever possible. Binary helpers are for explicit external
formats/interoperability, not permission to adopt a binary compatibility ABI.
Do not rewrite the whole kernel. The user explicitly removed arbitrary deadline
and commit-count priorities in favor of correctness and measured progress.

## Verified functionality

- Sparse full-width memory/MMU, permissions, ASIDs, precise traps and trusted
  user-to-kernel stacks; upper-address execution without namespace allocation.
- Per-VM instruction timer and two native C user contexts preempted in separate
  ASIDs, with private stacks/data and complete frame reclamation.
- Native page/PFN math, packed trit maps, bounded three-way buddy allocation,
  checked word memory operations and permission-preflighted user copies.
- Native K3O relocations/linker and separately compiled prerequisite components;
  this is not ELF or a GNU-compatible toolchain.
- Explicit binary32/binary64 protocol helpers and octet codecs; native C types
  remain T27. Compiler call arity checks and staged failure-safe code generation.
- Latest completed full regression checkpoint: 1,094,092 C checks, with 200 shell
  groups verified after the final runtime-read preservation addition. Independent
  arithmetic/native oracles are counted separately in LINUX_PORT_REPORT.md.
- Local atomic operations: 177 vectors / 2,136 values pass in release and
  ASan/UBSan/leak builds. Real timer stress retains protected updates under 601
  IRQs; the unprotected control loses 384,000 increments. Single-executor IRQ
  serialization only, not SMP/C11 atomics. Bad pointers, device/readonly RAM
  and physical target/output aliases reject without mutation; combined final
  validation is being rerun.

## Actual upstream evidence and blockers

Pinned upstream: Linux 6.18.67, linux/upstream.json. Verified source checkout at
`/tmp/k3-linux-upstream/linux-6.18.67`; temporary files may disappear across hosts.
Reproduction/export tools and SHA256 details are in LINUX_PORT_REPORT.md.
Kconfig defconfig passes. Host GCC is correctly rejected for target compilation;
manufacturing __K3__ on an x86 compiler is not a native port.

The existing linux/arch/k3 overlay contains simulator-dependent code and stale
architecture interfaces. Its file names do not establish implementation.
The actual frontend lacks GNU C typing/qualifiers, unsigned/wide semantics,
aggregate/pointer type handling, inline assembly, atomics/builtins and general
constant expressions. K3O lacks ELF/sections/archives/linker scripts/debug info.
Upstream binary bitmap/page/type assumptions require explicit, bounded native
adaptations; changing BITS_PER_LONG to 27 is not a valid solution.

## Exact next steps

1. Check the latest combined release/sanitizer logs after local-atomic and native
   word-cast changes; record the exact final counts and commit validated work.
2. Build reproducible compiler capability probes tied to real upstream source
   uses; distinguish rejection from silently accepted incorrect semantics.
3. Close the first validated frontend/backend gap with executable regressions,
   preserving T27 semantics. Keep this inventory updated after each change.
4. Replace the simulator-dependent arch/k3 entry/interfaces with real upstream
   contracts as the toolchain can compile them; do not bypass compiler guards.
5. Compile actual minimal upstream sources, link a genuine kernel and verify
   entry into start_kernel/early console before claiming any Linux boot.
6. Only after native userspace works, evaluate libc/BusyBox and Arch requirements.

Resume by reading CLAUDE.md, this file, git status and recent local commits.
Do not discard pending work. Native atomic sources/test and architecture-constraint
documentation were pending when this record was introduced. No pushes occurred.

## Compiler inventory checkpoint

`tools/probe_kernel_compiler.py` records 17 feature probes tied to existing
upstream reference files. The snapshot is Documentation/k3/compiler-capabilities.json.
Five native semantics execute correctly; twelve frontend features reject. These
are capability probes, not an upstream TU/kernel build. Native int/word-pointer
casts were implemented with full-range/pointer regressions; compiler shell groups
are now 84 (202 shell groups overall). Next frontend work must handle real type
metadata, qualifiers, character objects and pointer declarations without silently
turning unsigned/wide GNU types into native signed int aliases.

Local atomic implementation committed as b07db54. Targeted release and
ASan/UBSan/leak tests, including physical alias/device/readonly/null rejection,
passed. The combined release run at /tmp/k3-casts-atomic-full-release.log passed
with 84 compiler groups. Combined sanitizer rerun is still running at
/tmp/k3-casts-atomic-full-debug.log; inspect completion before recording it as
passed. Pending frontend work is native word casts plus the capability inventory,
which have targeted release/sanitizer validation and are ready for local commit.
