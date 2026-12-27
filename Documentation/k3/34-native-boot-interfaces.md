<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Native boot interfaces

This page records internal kernel contracts and the scope of the early
component tests for Linux 6.18.67 UP NOMMU. Statements about unverified
paths refer to those tests. See the [full kernel trace](36-trinitas-linux.md#verified-execution)
and the [Linux syscall ABI](03-syscall-abi.md#native-linux-entry-and-syscalls)
for later execution through user entry, scheduling and system calls.

## Reset, logging and interrupts

The reset symbol is `start` in head.o. Its relocations select the top of
the 6561-cell initial stack, `kernel_trap_entry` and `fn_k3_boot_start`.
The first four stack cells hold thread_info. The C entry disables IRQs,
checks the stack and binds init_task before calling `fn_start_kernel`.
The tests check symbol locations and reference order in separate objects.
The [first supervisor trace](35-first-kernel-entry.md) records the linked
entry and the actual upstream call to `start_kernel()`.

The setup object references a resident console descriptor and write callback
before `fn_register_console`. The callback calls `fn_writeb` at supervisor
MMIO cell 6000. Writes are counted, include embedded zeroes and map
characters above 255 to `?` at the UART boundary. The guest emitted the Linux
version, bootconsole registration and a command-line allocation panic
through this path.

On one executor, preempt.o owns `g_irq_stat`. softirq.o imports that cell.
The saved register pointer `g___irq_regs` has its own provider in
lib/irq_regs.o. Per-CPU scalar operations require one full T27 cell and
retain the generic raw versus IRQ-protected access rules. The compiled
IRQ setup references chip assignment and handler selection before vector
installation. Timer delivery and scheduler startup remain unverified.

## Boot RAM on the reference VM

The 128 MiB VM profile uses a supervisor identity map from `_stext` at
3^13 through 3^13 + 3^14 cells (exclusive). This covers PFNs 2187 through
8747. The low MMIO bank, supervisor control and temporary user-copy alias
are outside FLATMEM. The image through the page containing the last BSS
cell is reserved. No userspace mapping is implied by these PFN bounds.

Before memblock registration Linux replaces the loader permissions.
Resident code is supervisor RX. Complete rodata pages are read-only.
Data and new RAM are supervisor RW. A boundary page containing both
init code and writable init data can require supervisor RWX. New pages
are mapped, translated as RAM and backed with a guarded write before
they enter the allocator. The maximum buddy order is 7, or 2187 pages,
the largest aligned ternary block that fits this bank. The upper bound
for `pfn_valid()` excludes descriptor padding.

The guest trace reached `memblock_add`, `__memblock_reserve`,
`setup_initial_init_mm` and `free_area_init`. Linux later printed the
kernel command line. These observations establish early allocation.
They do not establish working userspace, page reclamation or an init
handoff to Trinitas.

## Fault recovery

The UP nofault path checks each native cell with the RAM-only MMU command
under local IRQ exclusion. User access requires a bound ASID and a temporary
supervisor alias. MMIO, address-space wrap and permission failures are
rejected. A partial copy can precede an error.

Translation alone cannot guarantee that a first write has backing storage.
The trap vector accepts a memory fault only at the guarded store PC in
supervisor ASID zero. It redirects the saved PC to the error return.
Without the installed vector or with a trap already active, the guarded
store returns `-EFAULT` before writing. This is a single recovery site.
General exception tables and nested fault recovery remain unsupported.

The guest tests exhaust the allocation budget after mapping a page and
compare the fault and ERET trace with the component link map. A separate
unprotected store still takes the fatal path. Kbuild compiles the upstream
`mm/maccess.o` callers. The tests execute their underlying copy primitives.

## Scheduler units

Deadline bandwidth uses 3^20 units and CPU capacity uses 3^10. Scaling a
54-trit value divides by 3^10 before narrowing. A high quotient limb rules
out a fit in any one-cell capacity. Scheduler feature switches occupy
individual Boolean cells in upstream feature order. The decimal debug
report reconstructs the Linux feature number only when read.

## Addresses and data

- A base page spans 729 cells. Round down using unsigned division followed
  by multiplication. Scatterlist links store the complete pointer separately
  from chain and end flags. DMA iteration checks the address before adding
  the page displacement. The guest tests include the maximum T27 address.
- An order-N page block contains 3^N pages. `k3_buddy_pfns` returns the two
  other aligned PFNs in ascending order. The allocator still needs to
  validate and merge both siblings under the zone lock.
- Linux block requests count 512-octet sectors using natural 54-trit
  offsets. There is no integral sectors-per-page shift for 729 cells.
  The BIO iterator and partition-flag tests cover arithmetic and metadata.
  They do not establish block device I/O or filesystem support.
- Character classification uses the upstream 256-entry table with one
  trit per class. Wider native values do not index that table. The guest
  checks ASCII classes, high cells and per-CPU exchange operations.
- At the clone3 boundary, the 64 selectors occupy three native flag words.
  The credential copy path reads positions 16 (CLONE_THREAD) and 28
  (CLONE_NEWUSER) using the same conversion as namespace operations. The
  LSM context length crosses the explicit u32 interface with a checked
  conversion. These object and selector tests do not verify process creation.
- The native object format collects `.softirqentry.text` and `.sched.text`
  into distinct ranges. REL17 displacements use final cell addresses.
  `.k3.literals` contains private, immutable, terminated records. The linker
  merges equal records using symbol boundaries, including embedded zeroes.
  Named arrays keep separate storage. The audit field
  `pre_relocation_footprint` measures placement even on unresolved imports.
  Only a successful link produces a final map.
- The compiler emits a private `.k3.uword` section when unsigned runtime
  arithmetic is needed. Its complete code and internal relocation targets,
  normalized to section offsets, determine whether two copies can share
  storage. Private labels do not become kernel exports. A reference outside
  the section is rejected. Division through two independently compiled
  objects runs at both tested guest bases.

## Signal, namespace and file state

- The upstream restart syscall dispatches through the current task's restart
  block. Guest tests exercise the default negative EINTR result and a real
  callback. This does not establish a userspace syscall entry convention.
- Clone selectors crossing the clone3 format boundary use explicit 64-bit
  fields. Native namespace tree parents retain the full pointer cell.
  Colour is separate. Upstream insertion, lookup and erasure are tested at
  both guest bases, including addresses beyond the balanced sign cut.
- The embedded descriptor table holds 27 entries per bitmap cell. The
  native reference and descriptor flags do not consume pointer digits.
  Open-file lifecycle and process creation still require kernel providers.
- Page cache positions use signed 54-trit offsets and 729-cell pages.
  The native block operation and its request flags occupy separate cells.
  Writeback errors occupy one atomic cell with eight natural errno trits,
  a seen trit and eighteen generation trits. Only an observed error advances
  the generation on replacement. These are internal representations, not
  disk, wire or userspace layouts.

## Process state and file operations

- The upstream exit and wait object exports `sys_exit`, `do_exit` and
  `kernel_wait4`. Native wait selectors use one Boolean trit per option.
  A digit of two is invalid. The numeric Linux exit status is the least
  nonnegative residue of the argument modulo 256, multiplied by 256.
  This remains true for negative arguments.
- Kbuild compiles upstream fork and CPU initialization. On the single
  executor, a new mm owns a nonzero ASID. A copied context cannot drop
  its parent's ASID. Creation and destruction exclude IRQs. A refused
  create returns `-ENOMEM`. A refused destroy traps because the kernel
  interface cannot report failure. Deferred teardown of an ASID saved
  by a trap remains open.
- The supervisor stays in ASID zero. Switching the mm selects the user
  copy binding. Lazy TLB entry clears it. Release retains access through
  the final child TID clear and futex wake. VM tests distinguish the same
  virtual address in two address spaces. Return to a scheduled user task
  remains unverified.
- The initial UID, GID and project maps exclude the native unsigned
  sentinel `-1`. Kernel capability sets hold 41 Boolean trits. The
  capget/capset boundary converts each set to two UAPI u32 fields and
  rejects non-octet cells on import. Tests cover the conversion and the
  upstream objects. Syscall dispatch and credential changes remain untested.
- Kbuild produces upstream scalar read/write, close, file release and
  PID query objects. File positions use signed 54-trit values. File table
  sizing scales the page budget by 729/10240 with wide intermediates.
  Vector I/O, the complete VFS and user syscall execution remain unverified.

These are object and component checks. A userspace init cannot yet rely on
an executable kernel, a working process lifecycle or a tested console fd.

## Mutex ownership

The UP kernel stores the unmodified T27 owner address in one cell and
WAITERS, HANDOFF and PICKUP in another (weights 1, 3 and 9). IRQ exclusion
covers both cells during compare-and-exchange. A failed exchange refreshes
the entire expected pair. This representation requires neither pointer
alignment nor reserved address bits. SMP and NMI observers are unsupported.

The upstream mutex object compiles. VM checks cover the pair operations
at the negative address endpoint and an unaligned owner value. They do
not exercise a contended sleep or a scheduler context switch.

## Process and file interfaces (component tests)

- Ptrace option and access-mode masks use trit positions. PEEKSIGINFO
  selectors cross a separate octet decoding boundary. The ptrace and
  usermode-helper objects compile, but process launch is unverified.
- The prlimit64 codec accepts eight little-endian octets per limit. It
  rejects malformed octets and saturates values beyond the native range
  to RLIM_INFINITY. Infinity encodes as eight 255s. Native sysinfo uses
  unsigned cell counts for procs and mem_unit.
- Upstream strncpy_from_user stops at NUL at the end of a mapped page.
  Continuing into an unmapped page returns -EFAULT. Truncation uses
  signed T54 offsets, an inclusive last position and -1 for EOF.
- Native command-line byte, short and ushort parameters have 9, 18 and
  18 trits respectively. The ullong parameter uses two unsigned T27
  limbs. The decimal getter appends a newline and NUL, counting only
  the former. Numeric helper tests cover overflow without mutation.

The VM tests call components directly. They do not establish syscall
dispatch, an init process, working file descriptors or a guest console.

## Conditional syscalls

In the pinned boot configuration, kernel/sys_ni.o defines 279 weak
function aliases at the address of upstream sys_ni_syscall. A strong
provider overrides its weak alias in either link order. A direct guest
call to fn_sys_io_setup without a provider returned -38 (-ENOSYS) at
both tested load bases. This tests the fallback function and relocation,
not a trap, syscall number assignment or userspace ABI.

## VFS, accounting and link boundaries

- The openat2 input contains three eight-octet fields in order (flags,
  mode, resolve). Each octet occupies one cell. The decoder rejects malformed
  octets, nonzero upper halves and unsupported combinations. O_*, AT_* and
  RESOLVE_* retain Linux numeric values. Internal LOOKUP_BENEATH and
  LOOKUP_IN_ROOT use trit positions 23 and 24. Guest tests execute the
  actual flag builder without opening a file.
- strnlen_user counts the terminator, returns count + 1 for an unterminated
  bounded span and zero on fault. VM tests cover a terminator in the last
  mapped cell and a fault in the following page. Mapping offsets use
  729-cell pages and T54 file positions. The tiny shmem configuration
  still depends on ramfs.
- Internal async cookies are unsigned T54 values. Native ucounts use
  seven index trits and ordinary RCU hlists with delayed reclamation.
  Guest component tests cover cookie arithmetic and reference-state
  boundaries. Callback dispatch and concurrent reclamation remain untested.
- The linker places the serialized ELF notes between __start_notes and
  __stop_notes. The default image limit is 2,302,911 cells. The explicit
  `--large-image` option allows a final image of up to 4,782,969 cells
  with a 128 MiB VM budget. Neither limit changes MMIO addresses or
  establishes the runtime load address. Use the final relocation map.

## Runqueues and idle entry (overlays 0276–0279)

- The syscall table resolves `fn_sys_sched_yield` to upstream yield code.
  It locks the current runqueue, invokes the donor class's yield operation,
  releases the lock with preemption controlled and calls `schedule()`.
  The guest tests exercise the runqueue lock separately. Userspace
  cannot yet depend on yielding or context switching.
- Scheduler clock samples and task time use two native cells, low limb
  first. Elapsed time is a modular T54 difference. Samples past the
  positive half range leave the clocks unchanged. CPU capacity uses
  3^10, bandwidth uses 3^20 and nice zero retains table weight 1024.
  Reciprocal weights keep the upstream numerical denominator 4294967296.
- `fn_cpu_startup_entry` is present in the idle object. Its default idle
  call lies in the half-open range bounded by `g___cpuidle_text_start`
  and `g___cpuidle_text_end` at link time. The boot configuration has no
  CPU idle governor. `core.o` now supplies `schedule_idle()`.
  No final kernel addresses or userspace ABI changes follow from this.

## Wait channels, scheduler classes and memory (0280–0286)

- A T27 frame at r3 holds the previous r3 followed by the saved r6.
  The wait-channel walker pins a blocked task's stack and checks each
  complete record using increasing stack-relative offsets. It skips
  scheduler and lock code. The saved frame belongs to the task, outside
  the five-cell thread structure. Fork clears it. This is a kernel
  convention and gives userspace no stack inspection interface.
- Kbuild emits 28-cell stop, deadline, RT, fair and idle class records in the
  boot configuration. The linker orders classes by scheduler priority.
  The later boot capture records the first switch from the boot task
  and the schedule_tail handoff to kernel_init.
- A virtual clock is a pair of natural T27 limbs. Its differences use
  signed T54 values. The weighted average rounds toward minus infinity.
  Lag scaling truncates toward zero. The fair parameter reader validates
  little-endian nice and runtime octets at the UAPI boundary. Runtime
  zero selects the default slice. Nonzero requests are clamped to
  100,000 through 100,000,000 ns. No sched_setattr syscall is verified.
- Normal and reclaimable kmalloc tables use indices 2 through 7 for
  9 through 2187 cells. SLUB packs used count, capacity and frozen state
  into one cell (13, 13 and 1 trits). The UP per-CPU update checks
  both the freelist pointer and transaction ID with local IRQs saved.
  Kbuild emits slub.o. Allocation, reclaim and freeing have yet to run
  together on a live heap.
- Static keys retain the upstream count test. Invalid pointer types
  fail at compilation. Guest tests check both initial states and count
  changes. The counting semaphore object imports the real timeout and
  wake queue paths. Blocking and wakeup have not run end to end.

### Native scheduler and entropy boundaries

- CPU accounting stores natural T54 nanoseconds. Tick updates and counter
  snapshots save and restore local IRQ state on UP. Adjusted task time
  uses the existing locked T54 split. Virtual CPU time, separate IRQ
  clocks, paravirtual steal time and SMP accounting are unsupported.
- The Linux sched_attr record retains its published little-endian octets
  in separate cells. Signed nice and the keep-policy sentinel use the
  signed 32-bit encoding. Runtime, deadline and period become T54 values.
  The internal schedutil flag stays outside the seven public flags.
  Guest arithmetic tests cover bandwidth admission, zero-lag time,
  replenishment overflow checks and signed parameters. They do not
  exercise syscall entry, hrtimer delivery or a real task handoff.
- BLAKE2s consumes octets. A raw kernel storage cell entering the input
  pool is encoded as six little-endian octets. The interrupt accumulator
  uses full SipHash lanes so a clock or pointer fits without truncation.
  Only the first two of four lanes enter each snapshot. Queue state is
  separate from the event count. No extra entropy is credited for
  encoding cells or for running the mixer.
- The selected kernel inputs include the RNG adapter and upstream CRNG
  provider. Entropy readiness and blocking behavior have not been verified
  in a running kernel.
- Kbuild compiles the upstream RNG provider. The provider exports
  k3_get_random_octets for the native adapter. The adapter owns
  get_random_bytes and the typed draws. ChaCha keeps 16 consecutive
  four-octet words so key erasure can overwrite words 4 through 11.
  The generic block updates counter word 12. The CRNG caller carries
  into word 13. Unsupported round counts trap on K3.
- Linux ioctl command numbers retain the direction, size, type and
  number fields of 2, 14, 8 and 8 bits respectively. Size counts T27
  storage cells. RNDGETENTCNT uses one cell and RNDADDENTROPY encodes
  a two-cell header. The command and iterator tests do not exercise a
  live random device.

## Memory and startup contracts (overlays 0297–0313)

- Each nonzero buddy order splits into three blocks of the next order
  down to 729-cell pages. Coalescing requires both siblings at
  the same order. Each pageblock uses nine trits, three groups per word.
  The fragment cache stores its address separately from allocation order
  and pfmemalloc state. Its reference bias counts the actual allocation
  plus one. A request for 32,805 cells consumes 59,049 cells at order 4.
- Memblock walks use two indexes and explicit cursor state. NOMMU offsets
  use T54 file positions. A negative signed pointer representation can
  identify a valid upper address. Do not sign-extend it as a file offset.
- On UP, rwsem owner metadata lives outside the pointer. Local interrupt
  exclusion protects the paired update. Owner spinning, debug tagging
  and SMP are unsupported. Tiny RCU sequence numbers advance by three,
  leaving the completed cookie 1 outside the sequence, including at wrap.
- Linker symbols delimit init storage, read-only data, exception entries
  and console initcalls. Relative calls may cross sections. The capacity
  check uses pooled input and layout padding before final relocation.
  Neither the diagnostic base nor the size limit assigns a runtime PC.
- Kbuild now supplies upstream kthread creation, zone iteration, VMA
  interval trees and formatted allocation. The last requires vsnprintf.
  These are kernel internals. No new syscall, userspace structure or
  runnable process entry has been verified.

## Delay calibration (overlay 0314)

K3 enables the generic calibrator in the upstream init archive. Both
the initial loops-per-jiffy value and the convergence seed are 4096.
A T27 left shift by 12 would give 531441. Trial counts double, refinement
halves the increment down to 1/256 precision and retry multiplies the
range by four. The object references volatile jiffies and printk.
The later periodic timer capture verifies calibration in VM fetch units.

## Execution and I/O contracts (overlays 0315 through 0325)

These are kernel-internal interfaces for the UP NOMMU configuration.
They establish no new userspace entry convention for Trinitas.

- The exclusive task extent is 3^27 cells, represented in an unsigned
  two-limb value with high limb 1 and low limb 0. Pointers still occupy
  one T27 cell. Argument pages hold 729 cells. The selected boot reaches
  upstream kernel_execve for four missing paths. Successful executable
  loading and return to user mode remain unverified.
- Direct streaming DMA returns a dma_map_result_t containing a T27 addr
  and a separate failed flag. Test dma_mapping_error before consuming
  addr. Never reserve the highest address for failure. Bus and device
  limits are inclusive. The entire nonempty span must fit one translation
  window without wrap. IOVA length and bounce state are separate fields.
  This covers the configured direct path. No device transfer was tested.
- File positions use signed 54-trit values. Split native offsets use
  base-3^27 limbs. The VM checks relative seek carry, overflow and
  preservation of the previous position on failure. This does not
  establish a binary off_t layout or a working userspace syscall.
- Calendar conversion reuses the wide time arithmetic. Legacy time32
  fields pass through checked octets. Native calendar arithmetic also
  covers dates before 1970. Clock sampling and timer interrupts remain
  separate dependencies.
- Early VFS helpers use native lookup and permission flags. AT selectors
  retain their published numeric values and the statx request crosses
  the four-octet interface. Driver initialization calls the upstream
  device, bus and class initializers. Their execution is unverified.
- Managed device resources use checked native size addition before
  allocation. The kobject event path references the wide sequence
  counter helpers. With CONFIG_NET disabled there is no netlink listener
  or verified userspace event delivery.
- For user memory, one unsigned long occupies one addressable cell.
  The upstream zero scan needs no partial-word masking. Guest tests
  check zero length, nonzero cells, an inaccessible second page, failed
  read zero fill, read-only write rejection and IRQ state. These cover
  _copy_from_user, _copy_to_user and check_zeroed_user. Compile-time
  size diagnostics in the higher-level wrappers are still unresolved.
- IRQ work claims update the pending, busy and type trits with an atomic
  compare-exchange loop. The VM exercises duplicate claims and a requeue
  between pending release and busy completion. This does not establish
  live timer delivery or a running scheduler.
- memremap accepts the normal coherent WB mapping with optional WT or
  WC fallbacks. WT-only, WC-only and encryption requests are unsupported.
  The VM exercises the policy across all 243 five-trit combinations,
  empty spans and the last cell. It does not perform a device transaction.

## VFS, clocks and integer formatting through overlay 0339

These are built-in kernel contracts for the UP, NOMMU, 100 Hz profile.
They establish no new syscall, libc or userspace startup ABI for Trinitas.

- Numeric mount selectors cross an explicit conversion into T27 superblock
  flags. Internal remount state stays private. A mount's write hold has
  separate storage so its list backlink retains all 27 trits. Dcache uses
  three Boolean trits for entry type and reduces hashes by bucket count.
- Inode versions use two atomic natural limbs under local IRQ exclusion.
  Raw counters wrap modulo 3^54. Managed values use 53 trits with the low
  trit reserved for the query marker. Query and increment keep the upstream
  retry loops and barriers. The NFS timestamp cookie is an external record.
- Maple nodes require 81-cell alignment. A child link adds 18 times the
  type and 9 if null slots exist. A root link adds 5 for the XArray node
  class. Parent links encode slot plus 2, with 1 for the root and a bare
  self pointer for a dead node. The tree pointer stays in ma_state.
  Radix nodes require nine-cell alignment and have 27 slots per level.
  Guest checks cover the highest natural index, all nine radix levels
  and Maple link transitions. Concurrent tree mutation remains unverified.
- Sequential file positions are signed T54. Native tests exercise actual
  list iterators across low-limb carry and the signed domain endpoints.
  They do not establish working read or seek syscalls.
- Timer state and the bucket number share one cell. Four low trits hold
  flags and the remaining digits hold the ordinal for eight levels of
  81 buckets. Hrtimer deadlines are signed T54 and overruns are natural
  T54. The volatile jiffies symbol aliases the low limb of jiffies_64.
  do_timer requires jiffies_lock and a jiffies_seq writer section.
- Clocksource counters wrap after 3^width ticks for widths 1 through 54.
  Conversion factors use mult / 3^shift. Clockevents use a checked
  one-cell hardware latch and two-cell nanosecond intervals. Guest tests
  cover rounding, rollover, rollback rejection and maximum idle bounds.
  The selected boot image registered jiffies and delivered IRQ 0.
  Adaptive minimum adjustment is unsupported.
- The upstream printf core exports sprintf and the bounded variants.
  The single-cell integer formatter and native numeric parsers have
  guest coverage. The selected boot image links the extended pointer
  formatter and sends printk through the K3 boot console.

### Kernel timekeeping

- Kbuild produces upstream timekeeping and NTP objects. The T27 port
  compiles seqcount readers in arch/k3/lib/time_read.o. The writer owns
  timekeeper_data. Signed T54 seconds and nanoseconds have two balanced
  limbs. Clock cycles and unsigned durations have two natural limbs.
- A tick is measured in nanoseconds scaled by 3^32 internally. The
  adjtimex frequency unit remains 1/65536 ppm. Native modes and status
  use 16 Boolean trits. PPS is unsupported. These are internal contracts.
  No guest syscall, live clock synchronization or RTC has been verified.
- The linker collects .noinstr.text between __noinstr_text_start and
  __noinstr_text_end. An isolated two-object VM test checks relocation
  and cross-section calls at both load addresses.

## Supervisor execution and diagnostics

- The first supervisor frame carries the entry function, argument and
  kernel-thread selector. User clones, supplied user stacks and TLS need
  a saved user exception context. The current path returns EOPNOTSUPP
  for those requests. The UP switch requires masked interrupts, no active
  hardware trap frame and a valid destination kernel stack. Guest tests
  switch stacks four times in each direction while checking the previous
  task, local variables, preemption binding and IRQ state.
- The unwinder follows increasing r3 frame links and saved r6 return
  addresses. A raw stack scan reports possible PCs in core or init text.
  A register dump uses the saved frame. Symbol addresses are image-specific.
- The panic_print parameter keeps its numeric interface. The diagnostic
  dispatcher decodes eight Boolean trits. Guest tests exercise all 256
  combinations and the upstream name parser. An early memblock failure also exercised
  the upstream panic and printk paths on the boot console.

## File interfaces and storage through overlay 0393

- A native select set holds 27 descriptors per cell. Each position is
  zero or one. Poll records use one descriptor cell and two octets each
  for events and revents. Restart deadlines store signed T54 seconds.
  The splice, tee and vmsplice entry points decode numeric selectors
  1, 2, 4 and 8 into private trits. File positions remain signed T54.
  The VM tested partial transfers and buffer release across ring wrap.
- The statx and extended attribute argument records contain 256 and 16
  octets respectively, one octet per cell. The xattr decoder accepts
  pointers through 3^27 - 1, rejects larger values with EFAULT and rejects
  invalid octets with EINVAL. Pointer decoding alone grants no access.
  Directory records preserve wide seek cookies across the wire boundary.
- Single-index XArrays have 27 slots per node and up to nine levels.
  Index walks cover the full unsigned word. The allocator's named ID
  limits are 65,535, 2,147,483,647 and 4,294,967,295. Guest tests cover
  traversal, mark propagation and cursor wrap. Multi-index splitting
  is unsupported. Device list deletion state lives outside the pointer.
- Writeback history uses T54 counts and halves once per period. The
  threshold calculation keeps the full product until division. Sync
  ranges reject negative positions, negative lengths and signed overflow.
  Zero length extends to EOF. Guest checks do not establish durable I/O.

## Boot through the missing-init panic (overlays 0403 through 0415)

- The reference UP NOMMU boot uses 6,561 pages of 729 native cells.
  Supervisor RAM starts at cell 1,594,323. The early allocator reserves
  the image through BSS before releasing spare pages to Linux. An
  independent single-cell compound head keeps every slab or LRU address
  distinct from the tail link. This changes the internal struct page size.
- MMIO cells 6006 and 6007 control the periodic instruction timer. At
  HZ=100 one jiffy spans 14,348,907 fetched instructions by default.
  IRQ 0 is an actual line. The VM consumes its edge on entry. A second
  acknowledgment in the handler could lose the next interval. The trace
  connects the saved PC to do_IRQ, the clockevent callback, do_timer
  and update_process_times. This measures guest virtual time only.
- The k3_ret_from_fork path hands control to Linux schedule_tail and
  kernel_init. After async initcalls finish, permanent supervisor text
  changes the identity-mapped init pages to read/write with execution
  disabled. Linux poisons and frees those pages. The boot console and
  its write callback remain resident. Strict kernel RWX is incomplete.
- The boot console is a printk sink. Opening /dev/console failed. The
  ramfs root contained no /init, /sbin/init, /etc/init, /bin/init or
  /bin/sh. No initial userspace stack, executable format, syscall ABI
  or successful user return has been verified for Trinitas.

See [the capture and reproduction procedure](35-first-kernel-entry.md).
