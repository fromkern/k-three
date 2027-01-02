# K-THREE agent and developer guide

Read [ISA.md](ISA.md), [README.md](README.md) and [the memory architecture](Documentation/k3/11-full-width-memory.md)
before changing architecture. `AGENTS.md` delegates to this file. Its original
9-trit summary is historical; the current word and instruction width is 27 trits.

## Current model

The user's native ternary direction is a hard constraint. Preserve the 27-trit
ISA/register model, full 3^27 word namespace, 729-word pages and native T27 ABI.
Adapt Linux common code to that model. Explicit binary-format helpers do not
authorize replacing it with a binary32 compatibility ABI or another CPU ISA.

- Balanced trits -1, 0, +1; words/registers are 27 trits, range
  `[-3812798742493, +3812798742493]`. Trytes are nine trits, range `[-9841,9841]`.
- Eight registers r0..r7. One 27-trit encoded instruction except two-word `LI`.
- ISA v1 has 29 opcodes (0..28), including ERET, SETVEC, LDT and STT.
  Immediate/branch fields are **17 trits**, range `[-64570081,64570081]`.
- Full logical and physical word namespace: 0..7625597484986, with uint64_t PC,
  trap state, image entry, device and DMA addresses. A register v<0 names 3^27+v.
- One sparse backend, 729-word pages, R/W/X/USER permissions and ASIDs. ASID 0
  initially maps nine identity pages; this is not an execution limit. Secondary
  ASIDs require explicit physical mappings. Unmapped accesses fault.
- LDT/STT retain legacy linear tryte addressing for immediate zero; optional
  #slot 0..2 encodes immediate 1..3 for a full-width word pointer plus tryte slot.
- All memory APIs check translation and permissions. Host MMU controls require
  supervisor mode. Device physical ranges are privileged and non-executable.
- Memory ownership is explicit: k3_vm_init for a fresh object, k3_vm_destroy before
  reinitialization or scope exit. reset preserves mappings/data. Allocation limits
  cover dynamic page/metadata storage; defaults are 64 MiB per VM.
- `bt_word` is 27 host bytes, not an int64_t or an eight-byte allocation unit.
  Packed words use 54 bits. Writers emit v3 with 64-bit base/entry; old v2 and base-zero text remain readable.
- One trap frame. Nested faults stop without replacing it; ERET requires a valid
  context. IRQs are masked during handlers and restored on return.
- MMIO base is 6000, text VRAM is 6030..6129. The MMU is host-managed reference software; no hardware walker exists.
- Optional supervisor MMIO control at 531441 exposes the MMU to guest software
  and supports trusted trap stacks. See Documentation/k3/12-supervisor-control.md.
- MMIO 6006/6007 is a per-VM periodic instruction timer, IRQ 0. Its interval is
  fetched instructions, not milliseconds; 6004/6005 independently read host ms.

## Commands

```sh
make clean
make -j4
make examples
make test
make debug
```

Use a 64-bit Linux host, GCC/Clang, GNU Make, Python 3 and coreutils `timeout`.
ASan/UBSan builds include leak detection, requiring process inspection outside
ptrace sandboxes. Report environmental failures separately; do not disable
assertions, drop tests or call skipped checks successful.

```sh
build/k3asm examples/factorial.s -o build/factorial.k3
build/k3vm -d build/factorial.k3
build/k3cc examples/hello_c.c -o build/hello_c.s
build/k3asm build/hello_c.s -o build/hello_c.k3
build/k3vm build/hello_c.k3
```

`k3linux` is a host simulation. `linux/kernel/vmlinux.s` is a custom assembly
demo, not upstream Linux. Most subsystem-named assembly files are placeholders.
Never present their names, boot strings or constant-return paths as implemented
kernel facilities.

## Coding and verification

Use C11 with `-Wall -Wextra -Wpedantic`, four spaces, no new external C libraries.
POSIX/Linux APIs are already used by host services. Keep core arithmetic portable.
Validate addresses before narrowing, sizes before multiplication, and binary
metadata before allocation. Full 27-trit multiplication can exceed int64_t;
use the trit implementation and the Python arbitrary-precision oracle.
Arithmetic VM faults preserve the destination, while low-level helpers wrap.
Right shifts round to nearest; compiler division truncates toward zero.

Host callbacks, filesystem syscalls, global bank/device tables and guest MMIO
are not a security sandbox. Preserve this warning in user documentation.
Do not claim a zero-leak guarantee or formal correctness from test counts.
Report individual test vectors/cases separately from assertion/check counts.

`k3cc` is an experimental compiler. It supports word pointers; array identity
must not be inferred from size (arrays of one element are arrays). CALL clobbers
r5, so the fifth parameter is passed on the stack. Follow the actual
[compiler ABI](Documentation/k3/08-compiler-abi.md), distinct from
[host syscalls](Documentation/k3/03-syscall-abi.md). Its type model is not
standard C. The t27-word-v1 sizeof/align/offset units match word storage; the
selected native Linux direction is documented in Documentation/k3/13-native-linux-abi.md.

## Native compiler and Kbuild work

Functions reserve their peak local frame once. GNU statement expressions save
entry SP in a scoped frame slot; nonlocal control transfers restore the target
context. Local expression AST nodes retain frozen offsets when names leave scope.
Do not reintroduce dynamic local pushes beneath live expression temporaries.
Native union layout and anonymous-member access are supported, but union
initializers and aggregate values/ABI remain unsupported.

`tools/k3-linux-cc` and `tools/k3-linux-ld` drive actual native backends. Do not
accept unsupported ABI/code-generation flags as no-ops or identify them as GCC,
GNU as/BFD or LLVM. The host preprocessor's backend feature queries are suppressed;
its directive arithmetic still needs native-radix adaptations. See
Documentation/k3/17-native-toolchain.md for real Kbuild object-rule tests and the
current top-level prepare blocker. Configuration and component success are not
an upstream kernel build or boot.

## Licensing and local work

The primary license for new original project work is EUPL-1.2. The historical Apache transition is
unverified; preserve existing notices and GPL v2/UAPI exceptions. Read
[LICENSING.md](LICENSING.md) before editing license declarations.
Never infer copyright ownership from Git author names alone.

Keep changes local and preserve existing work. Do not push or rewrite history.
Create commits only when the current user request authorizes them. Document architectural decisions and remaining limitations plainly.

## Chaos kilometre taşları

Her 500 committe (500, 1000, 1500, ...) `chaos/chaos.s` dosyasının yorum
bölümüne yeni bir Türk memesi, anekdot veya absürt hikâye ekle. Eski hikâyeler
de uygundur. Commit sayısını `git rev-list --count HEAD` ile ve mevcut kilometre
taşı başlıklarıyla karşılaştır; ulaşılan her eşik için tek bir kayıt tut.
Yeni kaydı mevcut hikâyelerin ardından ekle ve assembly kodunu koru.
