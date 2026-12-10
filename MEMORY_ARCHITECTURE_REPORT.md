# K-THREE full-width memory architecture

Date: 2026-12-10. This report supersedes the fixed-window memory findings in
AUDIT_REPORT.md. All changes are local; no remote publication was performed.
Measurements and test totals below describe the memory checkpoint `768f7f8`.
Subsequent guest supervisor controls and trap-stack support are specified in
[supervisor control](Documentation/k3/12-supervisor-control.md); current Linux
bring-up results are in [LINUX_PORT_REPORT.md](LINUX_PORT_REPORT.md).

## Implemented result

The 6,561-word execution array and competing extended array have been removed.
One sparse backend now supplies full-width instruction fetch, LI literal fetch,
word/tryte data, translated DMA, host RAM buffers, image loading and debugger
access. A host-managed reference MMU provides sparse page tables, R/W/X/USER
permissions, address spaces, explicit aliasing and detailed page faults.

The existing 29 opcode assignments and 27-trit instruction format remain intact.
Existing small programs retain nine bootstrap identity mappings. They no longer
define the execution boundary. The regression suite executes above 16-bit and
32-bit limits and near the last architectural address. Compiler-generated code,
strings/globals, five-argument calls and a high stack run in the upper namespace.

This is functioning reference software. It is not a completed hardware page
walker, upstream Linux port, FPGA implementation or host-filesystem sandbox.

## Address representation and translation

| Property | Specification |
|---|---|
| Word namespace | 3^27 = 7,625,597,484,987 logical addresses |
| Logical/physical address range | 0..7,625,597,484,986 |
| Host address type | uint64_t / k3_addr |
| Register representation | v >= 0 maps to v; v < 0 maps to 3^27+v |
| Inverse | Addresses above 3812798742493 encode as address-3^27 |
| Final word pointer | Register value -1 |
| PC/trap/return/device/DMA fields | Full-width host addresses |
| Page size | 729 words = 3^6; 3^21 pages in each namespace |
| R/W/X | Required in both supervisor and user mode |
| USER | Additionally required for user access |
| Initial state | ASID 0, nine identity mappings, zero allocated backing frames |
| Unmapped access | Memory trap / UNMAPPED fault |
| Mapped, unwritten frame | Reads zero without allocating backing |

Address helpers validate before arithmetic/narrowing. PC advance from the final
word creates an invalid one-past sentinel; the next fetch faults. HALT at that
word succeeds. LI there faults because its literal is outside the namespace.
Branches reject underflow/overflow without wrapping. Assembler CALL rejects an
unrepresentable return address. Arithmetic ADD/SUB retain signed overflow traps;
pointer arithmetic across the signed representation boundary is not silently
changed into modular arithmetic. Constant full addresses can be loaded explicitly.

Page fault records include logical/physical address, access, ASID, user mode and
cause: address, unmapped, permission, allocation limit or device. Successful
handler fetches do not erase the record. Trap entry saves ASID along with the
existing PC/mode/IRQ mask and selects the configured handler ASID; ERET restores
it. The single-context, fail-stop nested-fault policy remains unchanged.

## Page tables and allocation

`core/memory.c` uses constant-size 257-bucket indexes and linked records only for
actual address spaces, page mappings and backed physical frames. Metadata is
not proportional to the architectural address-space size. There is no dense
multi-terabyte reservation or hidden fixed execution array.

Mappings key `(ASID, virtual page)` to `(physical page, permissions)`. Distinct
spaces can map different physical storage at the same virtual address. Explicit
aliases share one frame. Last-reference unmap reclaims the frame; dropping a
space releases its mappings. Destruction releases all mappings, spaces and
frames. `k3_vm_destroy` is now mandatory before reinitialization or scope exit.
CPU reset preserves data/mappings but resets CPU state and selects ASID 0.

The default dynamic allocation limit is 64 MiB per VM. Host APIs and
`k3vm --memory-limit BYTES` configure it. Accounting covers mapping/space nodes
and physical frames; static VM fields, malloc bookkeeping, tool buffers,
process-global peripheral arrays and the runtime are separate costs.
Mapped pages allocate no frame until first write. Multiword writes/loads allocate
all required pending frames before publication; allocation failure rolls back
pending metadata/frames and leaves prior contents unchanged. Limits are tested
as deterministic real allocator refusals; actual calloc failure uses the same
rollback path but physical host exhaustion was not intentionally induced.

The ASID 0 loader can provision missing identity mappings. Secondary spaces
require explicit mappings before load, avoiding accidental cross-space identity
sharing. Host supervisor map/unmap/protect/create/switch/drop controls are the
implemented MMU interface at this checkpoint. The later optional supervisor
MMIO protocol makes these controls accessible to guest software without new
opcodes. A hardware page-table format, TLB invalidation and RTL fault delivery
remain future architectural work.

## Memory, device and tool integration

- Fetch and LI literals require X. Word data requires R/W. Trytes use the same
  translated word and preserve the other two slots; write-only partial writes
  do not require guest read permission.
- Optional `LDT/STT A, [B], #slot` uses full word pointer B and slot 0..2,
  encoded as immediate 1..3. Immediate zero keeps legacy linear tryte addressing.
  Host linear tryte APIs cover all `3*3^27` slots. Other immediates are illegal.
- Physical device ranges are checked after translation. Supervisor R/W aliases
  can reach MMIO; user aliases and instruction fetch cannot. RAM buffer/DMA
  operations reject device ranges. Disk DMA validates the entire transfer before
  modifying RAM, including cross-page transfers and high addresses.
- Existing get/set memory APIs now use logical translation and permissions.
  Debug reads are side-effect-free RAM reads, not privileged physical peeks.
  Linux user-copy helpers additionally require USER even in supervisor callers.
- The bank service uses MMU remapping and reserved per-VM ownership aliases in
  ASID UINT32_MAX. The separate global copy-based bank store is gone. Ownership
  persists until destruction; ordinary last-reference unmap still reclaims RAM.
- Syscall buffers decode full register pointers. Child images honor high base
  and entry, inherit the per-VM dynamic allocation limit, and release their VM.
  SYS_EXEC uses heap image staging and a depth limit of eight.
- The VM runner, disassembler and debugger show full addresses. Breakpoints use
  a bounded sparse address list. Reset/save/read retain image placement. The
  compiler and runner/debugger accept a full-width `--stack ADDRESS`; the runner
  maps the page below that stack with R/W/USER permissions.
- Assembler `--base` relocates labels, branch calculations, return addresses and
  pointer words at assembly time. `LI r0, #@ADDRESS` encodes a logical constant.
  C globals/strings and nested calls are tested near the upper limit. Standard-C
  function-pointer types remain outside the existing experimental C subset;
  register indirect jumps/calls support full-width pointers.
- Forth accepts `--base`, assembles high labels and loads v3 metadata. K3-OS
  telemetry reports mapped/backed storage rather than treating a pool constant
  as installed hardware RAM.

## Images, ABI and compatibility

Binary writers emit version 3, a fixed **40-byte little-endian** header:
magic (4), version (2), reserved zero (2), entry (8), load base (8), word count
(8), payload bytes (8). Packed payload semantics are unchanged. Text images may
start with `@k3-v3 BASE ENTRY`. Canonical v2 binary headers remain readable at
base zero, and old metadata-free text defaults to base/entry zero.

Tool image capacity is a bounded 65,536-word staging policy, independent of
architectural addressability and VM mappings. The C API has no 6,561-word load
limit. Images crossing physical device words 6000..6129 with I/O enabled are
rejected instead of executing RAM behind devices. The existing c_os regression
is relocated to base 10000 with all of its output assertions retained.

Public VM layout, address signatures, memory lifetime, MMIO callbacks and image
metadata APIs changed; rebuild all consumers. Old config/ext-memory APIs were
removed rather than retaining an incoherent second backend. Custom I/O devices
must be registered before attaching their explicit per-VM device ranges.
Tests formerly inspecting a public fixed array now use protected accessors.
Boundary-rejection tests now distinguish unmapped bootstrap edges from the true
architectural boundary. Invalid-trit insertion is rejected through the API;
illegal instruction execution is still checked. No assertions were dropped to
hide failures.

## Actual measurements

These measurements describe checkpoint `768f7f8`, before the subsequent optional
supervisor control device and trap-stack extension. Later VM state grows slightly.

The upper-address C regression executed through PC **7625597484985** with:

| Metric | Measured value |
|---|---:|
| Mapped logical words | 7,290 (initial 6,561 plus one high page) |
| Backed physical frames | 1 |
| Dynamic mapping/space/frame storage | 20,040 bytes |
| Static VM object | 4,952 bytes |
| Total VM-owned accounted storage | **24,992 bytes** |

The separate assembly integration demo halts at **7625597484986**, the final
logical address. Its six-word payload plus v3 header occupies **81 bytes** on
disk. No preceding trillions of zero words are written or allocated.

A release `test_memory` child measured via Python `resource.RUSAGE_CHILDREN`
reported peak RSS 11,756 KiB in this session. That process-wide metric includes
runtime/launcher effects and is not a precise backing-store measurement. The
object/frame accounting above is the reproducible architecture-specific figure;
it excludes malloc overhead, globals, stack image buffers and process machinery.

The theoretical two-bit/trit stream capacity is about **51.47 TB / 46.81 TiB**.
Unpacked data at 27 bytes/word would instead be about 205.89 TB. Neither is an
installed physical-memory claim. Only mapped/written portions consume backing.

## Exact final verification

Linux x86_64, GCC 16.2.1, GNU Make 4.4.1, Python 3.14.10. Successful commands:

```sh
make clean
make -j4
make test
make -j4 debug
```

Release uses C11, -Wall -Wextra -Wpedantic, -O2. Debug uses ASan+UBSan,
-O0 -g3 -fno-omit-frame-pointer, ASAN_OPTIONS=detect_leaks=1 and
UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1. LeakSanitizer runs outside the
ptrace sandbox. Both final builds have **zero warnings** and no sanitizer or
leak errors. An intermediate debugger reset leak was found and fixed; it was
not suppressed. Existing interactive tests retain fixed input and timeouts.

| C suite | Release checks | Sanitizer checks | Failures |
|---|---:|---:|---:|
| ternary | 938340 | 938340 | 0 |
| VM | 14212 | 14212 | 0 |
| memory (12 explicit cases) | 271 | 271 | 0 |
| ISA | 137 | 137 | 0 |
| packed | 140257 | 140257 | 0 |
| syscalls | 175 | 175 | 0 |
| images | 127 | 127 | 0 |
| I/O | 66 | 66 | 0 |
| Linux host scaffolding | 138 | 138 | 0 |
| **Total check evaluations** | **1093723** | **1093723** | **0** |

Shell counters per configuration: assembler 23, extended assembler 9, examples
14, debugger 38, Forth 4, compiler 52, full-width memory/tool integration 14:
**154 successful check groups**, zero failed. These are not 154 distinct programs.
The independent Python oracle runs **2,453 vectors / 29,436 comparisons** in each
configuration and checks full-width products with arbitrary-precision math.

The new tests cover execution beyond 6560/uint16/uint32, final address and PC
boundary behavior, invalid addresses, sparse zeroing, limit failures and rollback,
reclamation, aliases and spaces, R/W/X/USER violations, cross-page literals and
trytes, trap ASID return, MMIO aliases, high disk DMA and DMA protection, high
image entries/text metadata, independent old-v2 headers, high C code/stack,
Forth, debugger reset/save/breakpoints, child execution and >6,561-word images.

Logs are in build/memory-audit (removed by make clean). The pre-memory source
snapshot is retained under /tmp/k3-before-memory. Component license notices and
the existing root LICENSE were preserved. New files do not relicense historical
Apache/GPL components; licensing limits remain those in LICENSES/README.md.

## Security limits and outstanding Linux/RTL work

The MMU enforces guest page/device permissions and virtual-space separation.
It does not isolate trusted host callbacks, host filesystem services, all process
resources or process-global simulated devices. Resource limits are per VM, not
aggregate process limits. No claim of complete sandboxing is made.

The Linux scaffolding has widened address/context fields and checked copying;
it is not an upstream Linux kernel port. Real compiler support, a Linux C ABI,
byte versus word units, power-of-two Linux page assumptions versus 729-word
pages, generic atomics, interrupt entry, context switching, executable format
and a guest MMU control protocol still require substantial work. An RTL design
must implement the same translation/permission/fault contract or explicitly
version a different mechanism. No installed FPGA RAM, performance result or
native three-state hardware is established.

## Modified files in this memory pass

- `AUDIT_REPORT.md`
- `CLAUDE.md`
- `CONTRIBUTING.md`
- `Documentation/k3/01-architecture.md`
- `Documentation/k3/02-memory-map.md`
- `Documentation/k3/03-syscall-abi.md`
- `Documentation/k3/04-mmio-peripherals.md`
- `Documentation/k3/08-compiler-abi.md`
- `Documentation/k3/11-full-width-memory.md`
- `ISA.md`
- `Makefile`
- `README.md`
- `core/disasm.c`
- `core/image.c`
- `core/image.h`
- `core/io.c`
- `core/io.h`
- `core/memory.c`
- `core/memory.h`
- `core/syscall.c`
- `core/vm.c`
- `core/vm.h`
- `examples/high_address.s`
- `linux/arch/k3/boot.c`
- `linux/arch/k3/include/asm/page.h`
- `linux/arch/k3/include/asm/processor.h`
- `linux/arch/k3/include/asm/ptrace.h`
- `linux/arch/k3/include/asm/signal.h`
- `linux/arch/k3/include/asm/uaccess.h`
- `linux/arch/k3/kernel/process.c`
- `linux/arch/k3/kernel/sched.c`
- `linux/arch/k3/kernel/setup.c`
- `linux/arch/k3/kernel/sys_k3.c`
- `tests/test_c.sh`
- `tests/test_image.c`
- `tests/test_io.c`
- `tests/test_linux.c`
- `tests/test_memory.c`
- `tests/test_memory_tools.sh`
- `tests/test_syscall.c`
- `tests/test_vm.c`
- `tools/k3asm.c`
- `tools/k3cc.c`
- `tools/k3dbg.c`
- `tools/k3dis.c`
- `tools/k3forth.c`
- `tools/k3vm.c`
- `MEMORY_ARCHITECTURE_REPORT.md`

The file list distinguishes this pass from the earlier uncommitted arithmetic
migration/stabilization baseline. The later request to start Linux work and
create meaningful local commits supersedes the earlier no-commit instruction;
no push is authorized or performed.
