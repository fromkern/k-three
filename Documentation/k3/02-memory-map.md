# Sparse virtual and physical memory

Logical and physical word addresses are uint64_t in 0..7625597484986 (3^27).
A signed register v represents address v when nonnegative and 3^27+v otherwise.
The PC and trap/return state carry logical addresses. Physical addresses appear
in page mappings, device bindings and translated MMIO callbacks.

The reference MMU maps 729-word pages with R/W/X/USER permissions. Supervisor
accesses still need R/W/X. The initial ASID 0 map contains nine identity pages
(0..6560) for small programs, but no backing is allocated until written.
Unmapped accesses fault; mapped unbacked pages read zero. A physical frame uses
729 * 27 = 19,683 data bytes, plus its linked-list header. There is no fixed
execution array, extended shadow array, dense theoretical-size page table or
separate bank backing store.

A constant 257-bucket hash index stores only actual mappings and written frames.
Each mapping identifies ASID, virtual page, physical page and permissions. Explicit
aliases share frames; unmapping the last reference frees a frame. Address-space
destruction removes its mappings. `k3_vm_destroy` frees everything owned by a VM.
The default 64 MiB dynamic limit covers mapping/space objects and frames, not
static VM fields, malloc bookkeeping, tool buffers or process-global devices.
Limit failures roll back pending load/write allocations before publishing data.

Host supervisor APIs create/switch/drop spaces and map/unmap/protect pages.
There is no implemented guest page-table walker or hardware MMU control ISA.
The loader may provision ASID 0 identity pages; secondary spaces require explicit
mappings to avoid accidental sharing. The old extension APIs were removed.

Word accesses, fetch, LI literals, tryte operations, DMA, host buffers and image
loading use one translation path. Device regions are reserved physical ranges,
checked after translation, so an alias cannot turn a device into user RAM.
Default device words 6000..6140 are supervisor-only and never executable.
The [graphics controller](04-mmio-peripherals.md#graphics-framebuffer)
occupies the final eleven words. User stacks
can occupy other words of that same page. Code/data overlapping device words
must be relocated. Debug reads are protected, side-effect-free RAM reads.

LDT/STT immediate zero uses a legacy linear tryte pointer. Optional slot syntax
uses a full-width word pointer and slot 0..2. Host tryte APIs use unsigned linear
tryte addresses 0..3*(3^27)-1, so all word slots remain addressable.

The legacy bank syscall remaps 729-word pages using this MMU. A reserved per-VM
ASID UINT32_MAX retains bank ownership until VM destruction; no copy-based global
pool exists. Devices remain process-global simulations, not isolated peripherals.

See ISA.md and Documentation/k3/11-full-width-memory.md for fault semantics, image layout,
actual measurements, compatibility changes and future Linux/RTL requirements.
