# Simulated peripherals

`core/io.h` defines the actual **word** addresses. Word LOAD/STORE callbacks
receive translated physical addresses only after page/device permission checks.
Device ranges are supervisor R/W and non-executable. RAM buffers and tryte
operations reject device ranges rather than bypassing device protection.

| Addresses | Simulation |
|---|---|
| 6000..6002 | UART data, status, stored control value |
| 6004..6007 | Monotonic ms limbs, per-VM instruction timer interval/control |
| 6008..6009 | Xorshift PRNG word/trit, not hardware entropy |
| 6010..6012 | CPU reset, halt, diagnostic LEDs |
| 6013..6018 | Instruction counter limbs, memory size, IRQ control, user bounds |
| 6020..6025 | RAM disk sector/DMA/count/command/status/capacity |
| 6026..6029 | Text display control, dimensions, GUI request stub |
| 6030..6129 | 20-by-5 text VRAM |

The UART status uses binary bit fields, not balanced trit positions. Control
register flags likewise use host bit masks. Registers 6004/6005 read host monotonic
milliseconds. Independently, 6006/6007 configure the deterministic instruction
timer described below. `k3linux` still supplies its own scheduler hook; that is
not a real 100 Hz hardware timer. The GUI launch register acknowledges a request
without launching a Wayland GUI.

## UART console

Reading 6000 consumes one input octet or returns the native word -1 when
no octet is available, including when a pipe is closed. A write flushes
one octet immediately so a prompt is visible before the next keystroke.
Linux without CONFIG_TTY can open device 5,1 through the K3 character
driver. The driver polls the data register with interrupts enabled, yields
when rescheduling is requested and leaves line editing to userspace.

Use `k3vm --no-syscalls` to keep the UART and other MMIO devices while
leaving the host TRAP callback unset. For an interactive session,
`--uart-terminal` also disables host input echo and canonical processing.
Ctrl-C, Ctrl-D and erase reach the guest. Ctrl-] interrupts the foreground VM
and restores the original terminal settings. Piped input needs no terminal
configuration. These options do not make the VM a sandbox.

## Reference instruction timer

6006 is a nonnegative interval in fetched K3 instructions. Writing it reloads
the countdown; writing zero also disables the timer. 6007 accepts binary bits
0 ENABLE, 1 ACK (clear pending IRQ 0), 2 TRIGGER (raise IRQ 0 immediately).
ENABLE requires a positive interval. Reading 6007 returns only bit 0 enabled
and bit 3 pending. Command bits are not latched. Negative intervals and unknown
control bits fail with a device fault without changing the timer or pending IRQ.

After each fetched instruction while the VM remains running, the enabled
countdown decreases. Zero raises IRQ 0 and reloads the interval. This includes
the guest STORE that enables the timer and instructions inside a handler;
unfetched page faults do not tick. Delivery occurs at the next VM step boundary,
with normal IRQ masking and the single-context policy. Repeated pending ticks
coalesce into one pending bit, and ACK does not restart the countdown.

Timer state is per VM, with no wall-clock thread or host on_step callback.
CPU reset clears it; global peripheral reset does not reset another VM's timer.
The previous implementation only stored an interval/control value globally;
this extension gives ENABLE actual behavior and makes ACK/TRIGGER write commands
instead of readable stored bits. Code that treated 6006 as milliseconds or
expected control command bits to echo must be updated. This deterministic clock
supports reference preemption tests, not a calibrated real-time clockevent/RTL.

`examples/timer_preempt.s` enters an infinite user loop with no TRAP instructions
and stops in the supervisor handler after five automatic IRQs. The handler
preserves the user registers and uses the trusted kernel stack. It verifies
user progress between interrupts; this is firmware, not a Linux scheduler.

The disk has 256 sectors of up to 64 guest words. READ/WRITE copy between a
process-global RAM array and guest base memory. `k3_io_disk_attach` only remembers
a path; it does not load or persist it, and SYNC does not write a host disk.
The demo ROMFS uses 16-word sectors and is not wired to this RAM disk backend.
User mode cannot access supervisor devices, including through physical aliases.
DMA is translated and checked against RAM R/W permissions before any transfer. Devices and custom registrations are
process global. IRQ_CTRL also has a legacy bit-8 mask/IRQ-7-clear overlap that
needs an ABI decision before hardware implementation.
