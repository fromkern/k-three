# Scheduler experiments

`linux/arch/k3/kernel/sched.c` implements a host-side eight-slot round-robin task
table. Slot 0 is idle, slot 1 is initialized as kinit; new tasks use slots 2..7.
It saves/restores registers, PC and mode. Timeslices count hook calls, not elapsed
hardware time. `k3linux` invokes its timer hook after each guest instruction.

`process.c` also contains an older separate four-slot table. These models are
not unified. Neither context switch saves a complete active trap frame or a
per-process address space. The assembly scheduler is a separate demonstration.
These are not evidence of a functioning upstream Linux scheduler or isolated
processes. VM IRQ entry itself uses the single trap-context policy in ISA.md.

The reference VM now also has a per-VM periodic instruction timer controlled
through MMIO 6006/6007. `examples/timer_preempt.s` demonstrates automatic IRQ 0
preemption of an infinite user loop, with a trusted supervisor stack and ERET.
It does not use the host scheduler hook or execute user TRAP instructions.
This supplies an actual preemption mechanism for guest kernel experiments;
it does not implement upstream Linux task switching or a calibrated 100 Hz clock.

`examples/process_switch.s` is a separate cooperative guest scheduler, with no
host task-switch callback. Two user ASIDs share virtual code/data/stack addresses
but have private data/stack frames. The supervisor saves all general registers
and PC/SP/ASID in protected records, selects the next return context through
the control device and executes ERET. Both processes verify their own register,
stack and data values after a yield. It supplies a tested context-switch protocol
for future native kernel work; it is not integrated with upstream task_struct,
signals, scheduling policies or the host simulation task tables.
