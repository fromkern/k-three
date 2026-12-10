# Supervisor control device v1

This guest-visible protocol is introduced for Linux/firmware bring-up. It controls
an implemented host-managed reference MMU; it is not a hardware page-table walker.
No opcode is added. An explicit host call enables a 32-word supervisor R/W,
non-executable device, default base 3^12 = 531441 (729-word-page aligned).
The containing page is mapped supervisor R/W in ASID 0; ordinary VM runs do not
enable it. Physical device checks protect all aliases, including user mappings.

Registers (word offsets): 0 command, 1 ASID, 2 VA, 3 PA, 4 R/W/X/USER flags,
5 last status (0 success, -1 rejected), 6 fault address, 7 fault access,
8 fault cause, 9 trap code, 10 trap reason, 11 saved PC, 12 saved ASID,
13 saved mode, 14 trap vector, 15 vector enabled, 16 fault ASID,
17 IRQ enabled, 18 user entry, 19 user stack, 20 dynamic allocation limit,
21 current ASID, 22 current mode, 23 accounted dynamic bytes, 24 backed frames.
Unassigned register accesses are rejected. Pointer registers use the signed
modulo-3^27 representation. ASIDs/flags/limits use nonnegative numeric values.

Commands: 1 MAP (ASID/VA/PA/FLAGS), 2 UNMAP (ASID/VA), 3 PROTECT
(ASID/VA/FLAGS), 4 CREATE (ASID), 5 SWITCH (ASID), 6 DROP (ASID),
7 ENTER_USER (current ASID, USER_ENTRY/USER_STACK), 8 SET_LIMIT (LIMIT),
9 TRANSLATE_RAM (ASID/VA/FLAGS -> PA).
Rejected commands preserve mappings and execution state and set status -1;
failed user-entry validation can also update the memory fault record.
ASID UINT32_MAX remains reserved for the
legacy bank service. All pages are 729 words; map/unmap/protect require alignment.
MAP creates no backing until written. Unmapping the last reference reclaims it.

TRANSLATE_RAM is a supervisor query for native user-buffer preparation. FLAGS
supplies a nonempty R/W/X access mask, optionally USER to require user access.
It checks the selected ASID/VA, all requested permissions and the configured
legacy user window when USER is requested, rejects every
physical device range even through aliases, and writes the exact translated
word address to PA only on success. Failure preserves PA. It does not read data,
allocate frames, change the current ASID, alter the active fault/trap record or
pin a translation against concurrent unmapping. Callers serialize MMU/staging
access. This is a reference-MMU query, not a hardware page-table walk or a
complete Linux exception-table/uaccess implementation.

SWITCH requires that the next PC is executable in the destination supervisor
space. Kernel code must arrange its stack and device mappings explicitly.
ENTER_USER requires X/USER on entry and W/USER on the first stack destination,
then atomically sets PC, r7 and user mode without manufacturing a trap frame.
Subsequent traps save that context normally and vector to the configured kernel
ASID. The opt-in trap-stack extension establishes a supervisor stack before
the entry path saves registers. Without it, entry code must establish its stack.

Fault/trap registers are read-only except saved PC, saved ASID and saved mode,
which may be changed only with an active trap context, and vector/enable/IRQ
configuration. A saved-ASID write requires an existing non-reserved space;
the selected return space cannot be dropped while the context is active.
This lets a privileged software scheduler choose a process for ERET after
restoring its software-saved registers and saved SP. Fault state persists across successful memory reads.
Writing VECTOR enables the supplied vector and captures the current ASID.
Writing zero to VECTOR_ENABLE disables and discards it; write VECTOR again to
enable a vector after disabling. A write of one to VECTOR_ENABLE is accepted
only when a vector is already configured.
This protocol does not define a complete Linux pt_regs/syscall ABI or guest ELF
ABI. Interrupt controller timing, PTE atomics/TLB semantics and RTL remain separate
work. Host filesystem syscalls are still trusted-program functionality.

Trap-stack extension: 25 fault-address-valid, 26 supervisor stack pointer,
27 saved user stack pointer, 28 stack-switch enable, 29 active IRQ (-1 outside
an IRQ handler), 30 pending IRQ bitmask, 31 trap-context-valid. Registers 29..31
are read-only. IRQ entry sets trap reason 6 (interrupt), code to the IRQ line,
and saved PC to the next interrupted instruction; explicit TRAP uses reason 5.
Configuring 26 enables
switching only after validating a writable supervisor-only RAM destination.
Validation uses the configured trap ASID, which can differ from the current
ASID used to enter a user process.
On user trap/IRQ entry, r7 switches to that trusted stack; ERET restores the saved
user r7. Other registers remain software-saved. Kernel-origin traps keep r7.
This avoids relying on an untrusted/unmapped user stack while saving registers.
The feature is opt-in and preserves existing VM behavior when disabled. A kernel
must separately protect its text/data and map user code; this is not a Linux
signal/context ABI by itself. Invalid fault addresses are reported as value zero
with register 25 clear, avoiding an ambiguous in-range pointer claim.

Validation on 2026-12-10: `make -j4 test` and `make -j4 debug` passed with
zero compiler warnings, ASan/UBSan errors or leak reports. Ten C suites performed
1,094,005 checks (including 198 supervisor-control checks and 150 I/O checks);
185 shell integration groups passed. The independent arithmetic oracle passed
2,453 vectors / 29,436 comparisons. These are check counts, not unique programs
or a proof of correctness. The firmware test asserts real UART output `K3`,
exit register 42 and a halted VM, and rejects execution without the control
device. Separate-ASID tests exercise user traps and IRQs with an unmapped user
stack, verify privileged text isolation, and restore user PC/ASID/r7 with ERET.

`examples/demand_page.s` additionally recovers from a real user LOAD fault at
VA 43046721. Guest code checks the fault cause/address/access, maps that page
to a different physical page at 387420489, verifies no data frame was allocated
by MAP, and returns with ERET to retry the same LOAD. The zero read and subsequent
STORE/LOAD of 123 succeed. The integration test asserts exactly two executions
of that user LOAD and exactly one handled fault. This is demand-paging firmware,
not Linux memory-management code.

`examples/process_switch.s` creates two user ASIDs with the same code/data/stack
virtual addresses and distinct data/stack frames. A guest supervisor handler
saves r0..r6, PC, SP and ASID in protected task records, selects another saved
context and returns through ERET. Both tasks yield once, verify every register
and their private data/stack markers, then exit once per ASID. The test requires
two yields and two distinct process exits. This is cooperative firmware
scheduling and a reference context protocol, not an upstream Linux ABI.
