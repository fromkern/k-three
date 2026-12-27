# Native T27 common-code port components

For a complete kernel build, follow the [Linux port guide](../README.md).
The [prepare script](../scripts/probe-native-prepare.py) copies the native
headers and selected libraries into `arch/k3` and applies the ordered
[patches](patches/) to Linux 6.18.67. The component tests below also run
independently of that kernel.

`tools/k3native.py` runs a host **preprocessor only**, then k3cc's native word
backend. No host C type layout or generated host machine code is used. The
wrapper expands include guards/function macros and publishes assembly only
after both stages succeed. The backend is still an experimental C subset,
not a GNU C compiler. Headers here deliberately use native word aliases and
explicit constants. Host preprocessor arithmetic in #if remains binary: trit
shift/bit formulas in conditional directives must be replaced by explicit
native constants during generic-code adaptation.

## Page and address arithmetic

`lib/page.c` provides native counterparts for Linux's binary formulas from
`include/linux/pfn.h`, page alignment and allocation-order calculation:

| Generic purpose | Native counterpart |
|---|---|
| PFN_DOWN / physical address to page | `k3t_addr_to_pfn` |
| PFN_PHYS / page to physical address | `k3t_pfn_to_addr` |
| offset_in_page | `k3t_page_offset` |
| PAGE_ALIGN | `k3t_page_align` with checked output |
| address + signed displacement | `k3t_addr_add` with checked output |
| size to pages | `k3t_words_to_pages` |
| get_order | `k3t_get_order`, blocks of **3^order** pages |

Addresses are native register representations: v>=0 names v; v<0 names 3^27+v.
All 3^21 PFNs fit positive native words. Conversion avoids multiplying a large
positive PFN into signed overflow. Page offset/PFN functions account for negative
register values without mistaking them for negative logical addresses. Checked
addition handles the signed encoding cut and rejects actual namespace underflow
or overflow. A raw C signed addition is not a substitute.

Output APIs return 1 on success, 0 on rejected arguments/range, and preserve
`*out` on rejection. An output pointer must be nonzero and refer to writable
mapped native storage. Sizes are nonnegative word counts; words-to-pages returns
-1 for negative size and get-order returns -1 for nonpositive size. These routines
do not probe installed RAM, allocate the namespace or bypass MMU permissions.

`tests/test_native_port.py` compiles and executes the actual T27 code and checks
2,192 boundary/random vectors / 21,920 returned values against Python's independent
unsigned-address mathematics, plus ABI/storage markers, stack balance and two
failed-build output-preservation cases. It runs in `make test` and `make debug`.
The VM consumes only actual mapped/backed storage. Linux's generic binary headers
must call the native interfaces explicitly; changing PAGE_SHIFT or BITS_PER_LONG
constants alone is insufficient.

## Packed trit maps

`lib/bitmap.c` replaces binary bitmap assumptions with 27 balanced trit cells
per native word: 0 is free, +1 allocated and -1 reserved/unavailable. It supports
checked get/set/range updates, counts, next-free search and aligned free areas.
Both nonzero states are occupied. Partial tail cells are ignored; rejected
updates preserve the map. Callers supply enough mapped words and serialize
updates; these operations are not SMP atomics.

Native shifts extract trits directly, including the most significant cell and
words at either signed limit. The independent Python cell-array oracle runs
566 cases / 10,754 comparisons against actual compiled guest code, including
partial tails, alignment, invalid arguments, the fifth-argument calling
convention and stack balance. Release and sanitizer configurations pass.

## Three-way buddy allocator

`lib/buddy.c` allocates blocks of 3^order pages and merges only when all three
siblings are free. Its checked reference region is at most 243 pages (order 5),
with a packed 364-node tree in 14 words. Free-bin counters, state and validation
scratch plus six monotone allocation hints bring total static metadata to 39 words. This is a bounded single-region
component, not a complete Linux zone allocator. Callers serialize mutations and
provide actual RAM; mapping, page clearing and RAM discovery are separate.

Allocation chooses the lowest eligible PFN. Per-order lower bounds skip already
exhausted prefixes until the next successful free, which invalidates all hints. Invalid frees, double frees, wrong
orders, exhaustion and reinitialization while allocations are live preserve the
allocator state. PFN zero is valid; allocation returns a separate success flag.
The independent Python free-bin model checks 1,151 transitions / 4,604 results
and 73 tree/bin/page-accounting audits. It includes a region near the top of the
27-trit physical namespace, full exhaustion and complete three-way coalescence.
Release and sanitizer builds pass, with balanced guest stacks.

## Word memory and bounded strings

`lib/string.c` provides word-native fill/move/compare and bounded string length.
Counts describe native words; fill stores a complete balanced word and compare
orders complete signed word values. These are explicit `k3t_*` interfaces,
not silently substituted binary `memcpy` or unsigned-octet `memcmp` semantics.
The copy operation handles overlap in either direction. It compares addresses
in logical namespace order, and checked traversal crosses the signed pointer
representation cut without overflowing native integer ADD.

Negative counts and spans crossing the namespace end are rejected before any
mutation; rejected output arguments retain their values. A zero count performs
no data access. Explicit data address zero is valid. Callers still provide mapped
storage: a permission or unmapped fault can interrupt an otherwise valid span,
so these routines are not atomic user-copy/fault-recovery interfaces or MMIO APIs.
The bounded-length operation validates its whole advertised span first.

The independent oracle exercises 288 cases / 10,656 values in actual guest RAM
at zero, above UINT32_MAX, across the signed representation cut and at the final
architectural word. It covers both overlapping directions, native value limits,
zero counts and rejected spans. The native boot loader uses the same move routine
to install its separately linked user image.

## Explicit binary64 protocol fields

`lib/u64.c` represents a binary unsigned-64 value as two native cells
`[low32, high32]`, each 0..4294967295. It provides wrapping add/subtract/multiply,
binary AND/OR/XOR/NOT, logical shifts, unsigned comparison, quotient/remainder
and little/big-endian octet codecs. These are explicit calls on limb values,
not native unsigned C typedefs, binary native shifts or a GNU ABI. The native
word/storage ABI remains T27. Compile this component with `--u32-runtime
runtime/u32.s` and link its page/address dependency.

The multiply splits low limbs into 16-bit pieces and normalizes a 33-bit cross
sum before invoking u32 helpers. Division aligns a binary denominator before
subtracting downwards; no intermediate represents an overflowing native product
or a 65-bit integer in one word. Arithmetic wraps modulo 2^64; shifts outside
0..63 return zero; division by zero follows the u32 helper policy q=0,r=input.

Codecs consume/produce **eight native octet cells**, each 0..255. They do not
reinterpret a native word or packed tryte as a binary byte. Invalid limbs,
endianness, input octets or namespace spans reject before output mutation.
Metadata output pointers must be nonnull; explicit codec data address zero is
valid. Normal mapped RAM is required: MMU/allocation faults may still interrupt
accesses. Checked traversal supports the signed pointer cut and namespace end.

The independent Python binary-integer/bytes oracle passes 240 vectors, four
namespace and three null-output rejections and an address-zero round trip:
11,783 value comparisons in total. It covers carry/borrow, full products, division, binary shift
boundaries, bad octets and native limit values. A separate object regression
links the protocol consumer, page helpers and binary64 component with its local
u32 runtime. Release and sanitizer runs pass. Signed binary64, GNU type
legalization and native wider balanced arithmetic remain separate work.

## Supervisor MMIO helpers

`lib/atomic.c` provides local IRQ save/restore and word exchange, compare/exchange
and addition for the single-executor reference VM. Addition wraps in the native
balanced 27-trit domain modulo 3^27. Operations mask guest IRQs, preflight RAM
permissions and reject physically aliased target/output words. They require
initialized backing and stable mappings. They are not SMP/C11 atomics, fences,
compiler `_Atomic` support or a substitute for hardware LR/SC.

The local-atomic oracle checks 177 word vectors / 2,136 values across the native
signed limits and pointer representation cut. A real supervisor timer stress
retains every protected update under 601 IRQs. An intentionally unprotected
read/delay/write control loses 384,000 increments, confirming the test exercises
actual interrupt interference. These results establish only single-core local
interrupt serialization, not a Linux memory model implementation.

`lib/control.c` bounds register indices and checks device status after every
staging write. A rejected ASID/flags value must not let a compound command reuse
the old staging value. The 34-operation guest regression checks rejected
map/unmap stages, reserved/negative ASIDs, invalid flags, readonly registers,
alignment and high physical addresses. Callers serialize the shared staging
registers, including against interrupts; individual checked writes are not a
transaction or SMP lock.

`k3t_translate` queries command 9 for a RAM-only translation. It returns an exact
encoded physical word address after ASID/access/USER-window checks, rejects
physical devices through aliases and preserves the output on failure. Querying
does not allocate backing, switch ASID or overwrite the active trap/fault record.
The host supervisor suite includes these cases; the native helper regression
now checks 68 returned values across staging and translation scenarios.

## Native word user copies

`lib/uaccess.c` implements explicit word-count `k3t_copy_from_user` /
`k3t_copy_to_user` for a serialized ASID-0 supervisor. It preflights complete
kernel/user spans and every word's permissions/device exclusion, then uses a
reserved temporary supervisor alias at 129140163 to move one page portion at a
time. Checking only page endpoints would miss a device occupying the middle of
a page. User copy addresses include zero, the signed representation cut and the
last architectural word. The temporary alias is removed after each portion;
an already occupied window is preserved and rejected.

The return value is the uncopied word count (zero on completion), or -1 for a
negative count/internal cleanup failure. Namespace/permission/device rejection
happens before mutation. Mapping-metadata quota failure returns the uncopied
count. Callers reserve the unmapped window, serialize the MMU/staging registers
against interrupts, and provide physically nonoverlapping buffers. There is no
SMP translation pinning or exception-table recovery: backing-allocation faults
or mapping changes can still trap during transfer. This is a checked reference
copy component, not a complete Linux uaccess implementation.

The independent model checks 242 cases / 16,423 returned values, including both
directions, cross-page/cut/end spans, R/W/USER rejection, missing ASIDs/pages,
occupied windows, full-word values, alias cleanup/backing accounting, two device
holes whose endpoints are RAM, and two mapping-quota failures. Release and
sanitizer configurations pass. Heavy sanitizer oracles run serially under the
`debug` target so their individual wall-clock limits measure the test itself.

## Native C user-mode integration

```
make native-boot
build/k3vm --control --stack 2000000 -d build/native-boot/native-boot.k3b
```

`boot/kernel.c` combines these actual C components with the guest MMU control
interface. Kernel, page, bitmap, buddy, memory, control and user-copy C sources compile as
separate K3O objects and link with checked native relocations. A separately
linked native C user image enters ASID 1 with protected
code and stack. Its first data LOAD faults; the C handler allocates/maps a zero
page and ERET retries that same instruction. The user stores/verifies 123 and
performs a private test trap-2 user-copy round trip (123 read by the kernel,
456 written back, return value 17) before restoring its data value. It then
prints `T27` through explicit traps handled by the guest kernel. No host syscall
callback resolves the fault.

All three user frames come from PFNs 10460352960..10460352962 near the top of
the physical namespace (encoded physical pointers are negative native words).
On exit, C verifies the allocation tree, removes the last aliases, frees all
three frames, checks backing-frame accounting returns to its baseline and
coalesces the 243-page buddy region completely. Success halts with r0=42;
r2 records the faulting user PC and r4 the first high physical PFN. The automated
test checks the trace visits the faulting PC exactly twice and rejects execution
without the MMU control device. Both release and sanitizer configurations pass.

This is a prerequisite integration harness, **not upstream Linux**. It has one
user address space, a single trap frame, no ELF loader, no VFS/init, no Linux
syscall ABI, no RAM discovery and no SMP locking. The test-only region represents
available guest RAM by configuration; it does not claim installed hardware RAM.
Supervisor image pages remain writable/executable, and completed ASID metadata
is reclaimed when the VM is destroyed. The final handler halts rather than
returning into the unmapped user image.

## Native C preemption and isolated tasks

```
make native-scheduler
build/k3vm --control --stack 2000000 -d build/native-scheduler/native-boot.k3b
```

`boot/scheduler.c` runs two instances of `boot/preempt_user.c` in ASIDs 1 and 2.
They share immutable user code and have private data/stack frames at identical
virtual addresses. Each first data read demand-faults; the guest handler assigns
the task identity in a separate physical page. The user loops compute a sum and
update private counters, invoking TRAP only to exit. A 20,000-fetched-instruction
timer preempts them, and C saves/restores r0..r6, PC, SP and ASID through protected
task records and ERET. Handler code pauses/acknowledges the timer and restarts it
before returning, so handler execution does not continuously retrigger it.

The test observes 10 timer preemptions and 10 pre-exit ASID transitions, both
faulting loads retried once per task, both complete arithmetic results and full
five-frame reclamation/coalescence. Success prints `T27S`, halts with r0=42 and
reports the IRQ count in r1. The runner's attempted-instruction trace appends
`asid=N mode=user|kernel`, making context transitions observable. Trace lines
describe the next attempted instruction; an IRQ/fault may precede its completion.

This is a single-core, two-task round-robin integration component, not the Linux
scheduler, POSIX processes, wall-clock scheduling, SMP or a booted Linux kernel.
It uses the same bounded reference RAM region and single hardware trap frame as
the demand-page harness. Native common-code routines and MMIO helpers are shared.

The new native port sources carry GPL-2.0-only notices. Existing licenses and
the root repository's separate provenance review are unchanged.
