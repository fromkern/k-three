<!-- SPDX-License-Identifier: EUPL-1.2 -->
# K-THREE

**zero has two sides**

K-THREE is an experimental balanced ternary computer architecture developed by
KernLabs. The repository contains a software reference implementation that runs
on conventional Linux hosts.

*KernLabs: A different kind of computing.*

[Repository](https://github.com/fromkern/k-three) · [ISA](ISA.md) ·
[Development guide](CONTRIBUTING.md) · [Licensing](LICENSING.md)

## Architecture

| Property | Reference implementation |
|---|---|
| Arithmetic | Balanced ternary, with trits `-1`, `0`, `+1` |
| Words and registers | 27 trits; signed range `-3812798742493..+3812798742493` |
| Registers | Eight general registers, `r0..r7` |
| Trytes | Nine trits; three trytes per word |
| Instructions | 27-trit encoding; `LI` consumes an additional literal word |
| ISA | Experimental v1, 29 implemented opcodes (`0..28`) |
| Immediates | 17 trits, range `-64570081..+64570081` |
| Address space | `3^27 = 7,625,597,484,987` logical and physical word addresses |
| Memory | Sparse mappings, 729-word pages, address-space IDs and R/W/X/USER permissions |

Nonnegative register values name their corresponding word addresses; a negative
value `v` names `3^27 + v`. The VM uses 64-bit host addresses for PCs and memory
metadata. Its initial 6,561-word mapping is a bootstrap arrangement, not an
execution limit. The namespace is not eagerly allocated or a claim of installed
RAM. Mapped pages without backing read as zero; writes allocate backing lazily.
The default dynamic memory quota is 64 MiB per VM.

The MMU is a functional, host-managed reference implementation. It is not a
hardware page-table walker. Packed words use two bits per trit; VM backing uses
27 host bytes per word plus metadata. See the
[memory architecture](Documentation/k3/11-full-width-memory.md).

## Components and status

| Component | Status |
|---|---|
| Arithmetic, ISA and VM | Implemented reference software with regression and independent arithmetic tests |
| Assembler, disassembler and debugger | Implemented tools, including full-width image bases and entry addresses |
| Image format | Version 3 executable images with 64-bit base/entry metadata; canonical v2 and legacy text input remain readable |
| `k3cc` | Experimental C subset with word pointers, arrays, simple structs and native word-sized storage |
| Native compiler driver and K3O linker | Preprocessing, assembly/object compilation and isolated upstream Kbuild object-rule integration and experimental native ELF transport; no complete GNU/kernel toolchain |
| Forth and K3-OS | Experimental Forth tooling and an assembly monitor with host services |
| Devices | Simulated UART, instruction timer, IRQs, PRNG, LEDs, RAM disk and text display |
| Native kernel prerequisites | Tested guest faults/retry, privilege separation, user copies, local atomics and two-task timer preemption |
| Upstream Linux | Linux 6.18.67 UP NOMMU with a native T27 boot image and embedded Trinitas console |
| RTL and FPGA | Planned; no verified implementation in this repository |

The C subset is not ISO C or GNU C. Its `sizeof` and alignment units are logical
words, matching its storage model. Qualified pointers, struct members, callbacks
and typed pointer arithmetic are implemented. Characters use nine-trit values in
one-word storage; native wchar values use a full 27-trit word. Native unsigned words use the full `0..3^27-1` range with
ternary arithmetic. Enums, native constant expressions, GNU `typeof`, nested
aggregate initializers, GNU statement expressions and static subobject pointers
are supported. Unions and anonymous members use native word layouts. Wider types
and other language features remain incomplete. See
[native types](Documentation/k3/15-native-types.md). Binary32/binary64 helpers serve explicit
interoperability formats; they do not replace the native T27 ABI. Read the
[compiler ABI](Documentation/k3/08-compiler-abi.md) before relying on it.

The image tools currently impose a 65,536-word resource limit, separate from the
architectural address space. Experimental C/kernel components have additional
implementation limits documented in [linux/native](linux/native/README.md).

## Build and run

Use a 64-bit Linux host, GCC or Clang, GNU Make/binutils, Python 3.12+, Git, a POSIX shell
and coreutils `timeout`. The C tools require no external C libraries. Python and
Git are used by the integration tests.

```sh
git clone https://github.com/fromkern/k-three.git
cd k-three
make -j4
make test
make debug
```

`make debug` builds and runs ASan, UBSan and leak checks. Leak detection needs an
execution environment that permits process inspection. Run the checks locally to verify the current checkout.

```sh
# Assemble and execute factorial; the register dump includes r1 = 5040.
build/k3asm examples/factorial.s -o build/factorial.k3
build/k3vm -d build/factorial.k3

# Compile the supported C subset, then assemble and execute it.
build/k3cc examples/hello_c.c -o build/hello_c.s
build/k3asm build/hello_c.s -o build/hello_c.k3
build/k3vm build/hello_c.k3

# Inspect the resulting image.
build/k3dis build/factorial.k3
build/k3dbg build/factorial.k3
```

## Kernel development

Linux 6.18.67 with the K3 patches builds the Kbuild `vmlinux` target for
the native T27 UP NOMMU configuration. The embedded Trinitas PID 1 runs
ksh and kutils on a trusted UART console. Host syscall services are disabled.

```sh
# Build once in a new directory, then start the VM.
linux/scripts/build-trinitas.sh --vmlinux /path/to/linux-6.18.67 build/trinity/final
make boot-vmlinux
```

At `ksh$ `, try `pid` and `kfetch --full`. Use `run pid` to see a child
process and its parent, or `run /bin/kbox cat /etc/os-release` to launch
an executable by path. Try `echo hello | grep hello > result` and
`cat < result`. Use `>>` to append and `2>` to capture errors.
Start a background job with `pause &`, inspect it with `jobs`, then
use `fg` and press Ctrl-C to interrupt it. Ctrl-] stops K3VM.
See [Trinitas on Linux](Documentation/k3/36-trinitas-linux.md) for the
ELF and boot verification steps, configuration limits and the earlier
`make boot-trinitas` selected-object image.

`k3linux` is a separate host simulation and `linux/kernel/vmlinux.s` is an
assembly demo. For isolated firmware and scheduling experiments, use
the following commands.

```sh
make native-boot
build/k3vm --control --stack 2000000 -d build/native-boot/native-boot.k3b

make native-scheduler
build/k3vm --control --stack 2000000 -d build/native-scheduler/native-boot.k3b
```

These programs exercise real guest MMU/trap/timer behavior and native C
components. Three complete, unmodified upstream library files (`memcat_p.c`,
`argv_split.c` and `lib/math/lcm.c`) also execute with an explicitly isolated native component ABI and
real native dependencies. A narrow native GCD branch preserves the original
binary path and is tested with upstream LCM. Those tests do not compile upstream headers or execute
`start_kernel()`. The [native Linux ABI](Documentation/k3/13-native-linux-abi.md) documents the
selected architecture and current compiler limitations.

The [native toolchain probe](Documentation/k3/17-native-toolchain.md) also
compiles actual upstream compiler headers through real Kbuild object rules.
Native tool registration enables `ARCH=k3 defconfig` and top-level `prepare`
in the patched shadow. Upstream mk_elfconfig consumes native ELF transport
objects. The kernel executes native words from the linked K3B.

An FPGA implementation would emulate ternary operations with binary FPGA
resources. Native three-state electronics are a separate research goal.

## Security and development

Run trusted guest programs only. Host syscalls can access files with the host
user's permissions; callbacks, simulated devices and terminal services are not
a security sandbox. Page permissions do not isolate the host filesystem.

The project uses AI-assisted implementation and documentation. Changes require
review and reproducible tests; passing tests do not prove complete correctness.
See [CONTRIBUTING.md](CONTRIBUTING.md) and [CLAUDE.md](CLAUDE.md).

## License

**EUPL-1.2 is the primary project license for new original K-THREE work.**
[LICENSE](LICENSE) and [LICENSES/EUPL-1.2.txt](LICENSES/EUPL-1.2.txt) contain the
unmodified official European Commission text.

Individual files retain their applicable licenses. Historical Apache-2.0 files,
GPL-2.0-only components and Linux syscall exceptions are preserved. This is not
a blanket relicensing of third-party or ownership-unverified material.

See [LICENSING.md](LICENSING.md) and the per-file [REUSE metadata](REUSE.toml)
for scope, provenance gaps and the unresolved
Apache-2.0/GPL-2.0-only combined-binary concern.
