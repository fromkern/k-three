# Full-width memory contract

This design replaces the fixed execution array and extended-memory shadow pool.
Logical and physical word addresses are uint64_t values 0..3^27-1. A signed
27-trit register value v names v when nonnegative, or 3^27+v when negative.
Thus -1 names the last word. PC advancement and branches never wrap: an address
outside this namespace faults. Arithmetic instructions retain signed semantics.

The host-managed reference MMU uses 729-word pages, sparse mappings keyed by
(address-space ID, virtual page), and shared physical pages keyed by physical
page number. Permissions are R/W/X plus USER; supervisor mode still requires
R/W/X. Unmapped accesses fault. Mapped pages read as zero until first write.
Unmapping the last reference reclaims backing storage. Host-configurable byte
limits cover mapping/space metadata and backing pages; failed allocations do
not publish partial mappings or writes. Secondary spaces require explicit physical mappings before loading, preventing
implicit cross-ASID identity aliases. A small initial identity map preserves
low-address examples; it is not the architectural address-space limit.

The control interface includes supervisor-only host map/unmap/protect/switch
APIs and the optional [guest supervisor MMIO protocol](12-supervisor-control.md).
No new privileged instruction is introduced. A future hardware MMU still needs
page-table storage, invalidation and RTL trap delivery. Page faults retain address, access, ASID, mode
and cause. MMIO is reserved at physical ranges, checked after translation so
aliases cannot bypass device permissions. DMA uses translated, checked RAM.

Existing LDT/STT with immediate zero retain linear tryte-address semantics.
An optional third assembler operand #0/#1/#2 selects a tryte within a full-width
word pointer (encoded as immediate 1/2/3). Other immediate values are illegal.
This uses previously unused bits and preserves all 29 opcode assignments.

Images v3 explicitly store 64-bit load base and entry addresses. Tools relocate
labels at assembly time; no runtime relocation guessing is permitted. Old text
and v2 binary images retain base zero. Register pointers are encoded modulo 3^27;
host addresses and image metadata are unsigned logical values. Compiler pointer
arithmetic remains signed arithmetic and faults at its signed overflow boundary;
it does not silently become modular arithmetic.

Memory regression tests are in tests/test_memory.c and tests/test_memory_tools.sh. Binary v3 uses
40 little-endian header bytes; text metadata is `@k3-v3 BASE ENTRY`. Canonical
v2 images remain readable at base zero. The C ABI remains experimental and is
not an upstream Linux ABI. The implemented guest protocol controls the reference
MMU. A page-table walker, TLB/invalidation and atomic/PTE rules still need
architecture decisions; no hardware implementation is implied.

## Interpreter caches

`k3_vm_step` executes one instruction with the architectural trit arrays.
For longer runs without a per-step observer, K3VM can also cache the
mathematical values of the eight balanced words. It checks results against
the signed 27-trit range, shifts by powers of three and uses the trit
multiplier for the full product. Stores publish all 27 trits immediately.
The decode and value caches compare every source trit before reusing an
entry, including after writes through aliases and changes of address space.
LI always checks its second word independently.

An uninterrupted run can reuse a page pointer only after checking the
current ASID, access permission, user window and physical device ranges.
Read and write checks are separate. No pointer survives a return to the
single-step engine. This happens before a device access, fault, interrupt
or other operation that could change the memory context. Runs end no
later than the next instruction timer expiry. The VM publishes registers,
PC and counters before handling the event. A failed fetch still consumes
no timer tick.

Scratch space belongs to one run and does not change guest RAM or its
allocation limit. On allocation failure the single-step engine continues.
`tests/test_vm.c` compares the two execution paths across IRQs, remapping,
user bounds and self-modifying code.
