# K-THREE

**Zero has two sides.**

K-THREE is an experimental balanced ternary architecture and software reference
model developed under **KernLabs — A different kind of computing.** It includes
an assembler, VM, disassembler, debugger, C-subset compiler, Forth interpreter,
and experimental system software. It runs on conventional binary Linux hosts.

## Verified architecture

| Property | Current local implementation |
|---|---|
| Number system | Balanced ternary: trits `-1`, `0`, `+1` |
| Data word and general registers | 27 trits, range `-3812798742493..+3812798742493` |
| Registers | Eight, `r0..r7`; no hardwired zero register |
| Tryte | Nine trits, range `-9841..+9841`; three per word |
| Instruction encoding | 27 trits; `LI` also consumes a 27-trit literal |
| ISA | Experimental v1: 29 implemented opcodes, 0..28 |
| Immediate | 17 balanced trits, `-64570081..+64570081` |
| Logical and physical namespace | 3²⁷ = 7,625,597,484,987 word addresses; uint64_t host PCs |
| Data access | `LOAD`/`STORE` use word addresses; `LDT`/`STT` use tryte addresses |
| Protection | R/W/X and user page permissions, address spaces, supervisor device ranges |
| Memory management | Functional host-managed sparse paged MMU; 729-word pages |

Every signed register value is an address: nonnegative values keep their numeric
address, and a negative value `v` names `3^27 + v`. Thus `-1` names the final
word. PCs, trap state, device/DMA addresses and image entry points use 64-bit host
addresses. Fetch and data accesses use the same translation and permissions.
Address arithmetic/fetch does not silently wrap past the namespace boundary.

The initial nine identity-mapped pages preserve small examples; **6,561 is a
bootstrap mapping size, not an execution limit**. Physical backing is allocated
only when written. Unmapped accesses fault, and mapped unbacked pages read zero.
The default dynamic allocation limit is 64 MiB per VM, configurable through the
host API and runner `--memory-limit BYTES`. Use `k3_vm_destroy` to release a VM.

Architectural capacity is about **51.47 TB (46.81 TiB)** at two bits per trit.
This is neither installed RAM nor a host allocation. Actual backing currently
uses 27 host bytes per word, plus sparse mapping metadata. The upper-address
regression runs with one backing page and about 25 KB of VM-owned storage.
See [MEMORY_ARCHITECTURE_REPORT.md](MEMORY_ARCHITECTURE_REPORT.md) for measurements.

New binary images use explicit **v3** 64-bit load-base and entry metadata.
Canonical v2 binary images and old text images are read at base zero. Old 9-trit
instruction images still require reassembly. See [ISA.md](ISA.md) and the
[memory model](Documentation/k3/02-memory-map.md).

## Build and run

Tested on a 64-bit Linux host with GCC, GNU Make, Python 3, a POSIX shell and
GNU `timeout` (coreutils). The tools use Linux/POSIX terminal and system APIs;
C source uses `-std=c11 -Wall -Wextra -Wpedantic`. No third-party C libraries
are required. Python generates the demo ROMFS and runs the arithmetic oracle.

```sh
make clean
make -j4
make test
make debug
```

`make debug` runs ASan, UBSan and LeakSanitizer. LeakSanitizer requires a host
that permits process inspection; a ptrace sandbox can prevent it from running.
Current results are recorded in [MEMORY_ARCHITECTURE_REPORT.md](MEMORY_ARCHITECTURE_REPORT.md);
[AUDIT_REPORT.md](AUDIT_REPORT.md) records the earlier stabilization baseline.

```sh
# Assemble and execute 7!; the register dump includes r1 = 5040.
build/k3asm examples/factorial.s -o build/factorial.k3
build/k3vm -d build/factorial.k3

# Compile the supported C subset, assemble, then run.
build/k3cc examples/hello_c.c -o build/hello_c.s
build/k3asm build/hello_c.s -o build/hello_c.k3
build/k3vm build/hello_c.k3

# Inspect or debug the same image.
build/k3dis build/factorial.k3
build/k3dbg build/factorial.k3

# Assemble demos and start the K3-OS monitor; 'exit' or EOF leaves it.
make examples
build/k3vm build/examples/k3os.k3

# Forth compiler and REPL using the reference VM.
build/k3forth
```

The VM CLI defaults to an instruction budget; `-s N` sets it explicitly.
Exit statuses are 0 for a halt, 1 for input/usage failure, 2 for a trap and
3 for budget exhaustion. Instruction budgets cannot interrupt blocking host I/O
or sleeping syscalls. Automated interactive examples use fixed input and a
wall-clock timeout.

## Execute at the upper address boundary

```sh
build/k3asm --base 7625597484981 examples/high_address.s -o build/high.k3b
build/k3vm -d build/high.k3b
# r0 = 42; halt PC = 7625597484986, the final logical word address.

# Compile and link C at a high address, with a separately mapped high stack.
build/k3cc --stack 7625597484900 examples/hello_c.c -o build/high-c.s
build/k3asm --base 7625597482000 build/high-c.s -o build/high-c.k3b
build/k3vm --stack 7625597484900 -d build/high-c.k3b
```

An optional supervisor control device is available for kernel/firmware bring-up:

```sh
build/k3asm examples/supervisor_boot.s -o build/supervisor.k3b
build/k3vm --control -d build/supervisor.k3b
```

This **firmware demonstration is not Linux**. The guest maps user memory,
protects kernel text and stack, enters user mode and handles console/exit traps
on the trusted supervisor stack. It prints `K3` and halts with r0=42. See the
[control protocol](Documentation/k3/12-supervisor-control.md).
`examples/demand_page.s` recovers from an unmapped user LOAD through a guest
handler. `examples/timer_preempt.s` preempts an infinite user loop with five
automatic instruction-timer IRQs; run either with `--control`. These firmware
tests exercise kernel prerequisites and do not boot an upstream Linux kernel.

The selected native T27 common-code work also has executable C page/address,
packed-trit map, three-way buddy and checked word-memory components. `make
native-boot` exercises C demand paging with high physical PFNs; `make
native-scheduler` runs two isolated C tasks with timer preemption and complete
frame reclamation. See [native components and limits](linux/native/README.md).
`examples/process_switch.s` additionally switches two guest ASIDs with private
data/stacks, preserving all registers through a software scheduler and ERET.

The assembler resolves high labels and return addresses to full-word pointers;
`LI r0, #@4294967296` explicitly encodes an unsigned logical address. Ordinary
numeric literals keep signed arithmetic semantics. The optional third operand
in `LDT r0, [r1], #2` selects a tryte within a full-width word pointer. Existing
two-operand LDT/STT retain their linear-tryte pointer behavior.

The tools accept images up to 65,536 words as a bounded host-buffer policy.
This is independent of the architectural execution range and API memory limit.
With I/O attached, physical words 6000..6129 are reserved supervisor devices;
images overlapping them must be relocated, such as `c_os.c` at base 10000.

## Implementation status

| Component | Status and scope |
|---|---|
| Arithmetic, VM and ISA tools | Implemented reference software, with regression tests |
| `k3cc` | Experimental C subset; word pointers, arrays, strings and simple structs |
| Native objects | Experimental K3O relocations and Python linker; separate native C components, no GNU/ELF target |
| `runtime/u32.s` | Native binary-32 software helpers, callable through explicit k3cc builtins; standard C typing remains unfinished |
| Binary64 fields | Explicit two-u32-limb arithmetic and octet codecs compiled to T27; no native unsigned-long-long type |
| `k3forth` | Experimental compiler/REPL emitting assembly and running the VM |
| MMIO | Simulated UART, per-VM periodic instruction timer, PRNG, LEDs, IRQs, RAM disk and text VRAM |
| K3-OS | Assembly monitor plus host terminal UI/syscall services |
| Linux work | Preliminary architecture scaffolding, host simulations and assembly demos |
| RTL and FPGA prototype | Planned; no verified implementation in this repository |
| Native three-state electronics | Separate future research |

`k3cc` is not a conforming C compiler. It implements address-of, dereference,
word pointer arithmetic and indexing, including one-element arrays. It has no
type-safe pointer model, array bounds checks, standard library or stable Linux
ABI. `sizeof` reports architectural trytes while its backend uses word slots
and word pointers; byte-oriented C compatibility remains unresolved. The
[compiler ABI](Documentation/k3/08-compiler-abi.md) documents actual calls.

`linux/` is **not a completed, bootable upstream Linux port**. `k3linux` is a
host simulation, and `build/vmlinux.k3` is a custom assembly demo. Many files
named after Linux subsystems are constant-return placeholders. A printed boot
banner, a generated patch, or passing host tests does not establish Linux
compatibility. See [Linux limitations](Documentation/k3/10-upstream-patching.md)
and the [real upstream bring-up report](LINUX_PORT_REPORT.md). The report pins
Linux 6.18.67 and distinguishes successful Kconfig generation from the blocked
native kernel compilation. The selected direction is the
[native ternary ABI](Documentation/k3/13-native-linux-abi.md), with generic Linux
adaptations. Python 3.12+ and Git are needed for the Linux tooling
integration tests included in `make test` / `make debug`.

An FPGA prototype would emulate ternary operations using binary FPGA resources.
That is distinct from native electronic logic with three physical states.
There are no verified hardware capacity, throughput or power claims.

## Security model

Run trusted programs only. Default host syscalls can read, create, overwrite,
rename and remove files accessible to the invoking user. `SYS_EXEC` runs guest
images and shares process-global host services. MMIO/DMA, host callbacks and
terminal control are not an isolation boundary. `--no-io` disables the default
host callbacks in `k3vm`; it is not an operating-system sandbox. Do not run an
untrusted image with access to valuable files or a privileged host account.

The legacy bank service now remaps pages in this same MMU and retains owned
banks through a reserved per-VM address space. It has no separate copy-based
backing store. Devices remain process-global simulations; the MMU does not
isolate host filesystem calls or provide a completed hardware page walker.

## Development and provenance

K-THREE is an independent, AI-assisted engineering project. AI tools have been
used for implementation, debugging and documentation, including this audit.
Generated code and claims require review and reproducible verification. The
current tests provide evidence for specific behavior, not a proof of correctness.

[CONTRIBUTING.md](CONTRIBUTING.md) gives development commands and
[CLAUDE.md](CLAUDE.md) gives agent instructions. The audit report identifies
remaining defects and architectural decisions before wider distribution.

## Licensing

The intended default for new original work is **EUPL-1.2**, in [LICENSE](LICENSE).
The transition from Apache-2.0 is incomplete: historical unmarked files require
provenance and rights-holder verification and are conservatively retained under
their previous Apache terms. Existing GPL v2 components and UAPI
`Linux-syscall-note` exceptions remain under their own notices. No blanket SPDX
replacement or claim of completed relicensing is made.

See [LICENSES/README.md](LICENSES/README.md) for the component inventory,
preserved texts and unresolved provenance. A combined distribution needs review
of its actual component licenses; this repository is not uniformly EUPL.
