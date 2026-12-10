# Native upstream architecture port status

This directory is an incomplete historical overlay. It is not a booted Linux
architecture. Preserve the compiler-target guard: host x86 objects are not K3
objects. The native ABI direction is documented in
Documentation/k3/13-native-linux-abi.md at the repository root. Upstream baseline is pinned in linux/upstream.json.

## Confirmed interfaces still requiring replacement

- include/asm/bitops.h hardcodes BITS_PER_LONG=64 and host binary operations.
  It is not the native packed-trit map ABI. Changing the constant to 27 alone
  cannot fix the algorithms or native integer semantics.
- include/asm/atomic.h uses host int64_t and unprotected read/modify/write.
  Native local IRQ-serialized word operations are tested in linux/native;
  they must not be presented as SMP or GNU/C11 atomic support.
- include/asm/cmpxchg.h ignores the object size and operates on host unsigned
  long. Native word operations have explicit mapping/alias/IRQ requirements.
- include/uapi/asm/ptrace.h still uses __u16 epc and host binary register fields.
  A real UAPI must encode full logical PCs and native T27 register storage,
  with explicit external serialization rather than host-layout assumptions.
- include/asm/page.h labels itself a simulator definition. Binary PAGE_SHIFT /
  PAGE_MASK formulas cannot represent 729-word pages or signed pointer encoding.
- kernel/entry.S dispatches custom firmware services. It is not the upstream
  kernel entry/start_kernel path or an implemented Linux syscall ABI.

Do not copy the host headers into the native ABI or claim native kernel support
from their existence. Preserve their licenses while replacing interfaces with
verified upstream contracts. Use actual upstream build results for milestones.

## Implemented prerequisites to integrate

linux/native contains separately compiled native page/PFN/address routines,
trit maps, three-way buddy allocation, user copies, local word operations and
MMIO control. Native firmware verifies real faults/retry, privilege isolation,
timer preemption and physical-frame reclamation. These use the experimental
t27-word-v1 compiler and K3O linker. They do not supply GNU C, ELF relocation
interfaces, kernel architecture headers or Linux boot.

Next work is closing measured frontend/object gaps, then compiling real
architecture entry/setup sources with upstream headers, minimal configuration
and verifiable start_kernel/early-console execution. Kernel subsystems should be
reused wherever possible; isolate native changes and explicit binary-format
boundaries. Do not synthesize boot messages to stand in for those milestones.
