# Simulated peripherals

`core/io.h` defines the actual **word** addresses. Word LOAD/STORE callbacks
receive translated physical addresses only after page/device permission checks.
Device ranges are supervisor R/W and non-executable. RAM buffers and tryte
operations reject device ranges rather than bypassing device protection.

| Addresses | Simulation |
|---|---|
| 6000..6002 | UART data, status, stored control value |
| 6004..6007 | Monotonic timer limbs, stored interval and control |
| 6008..6009 | Xorshift PRNG word/trit, not hardware entropy |
| 6010..6012 | CPU reset, halt, diagnostic LEDs |
| 6013..6018 | Instruction counter limbs, memory size, IRQ control, user bounds |
| 6020..6025 | RAM disk sector/DMA/count/command/status/capacity |
| 6026..6029 | Text display control, dimensions, GUI request stub |
| 6030..6129 | 20-by-5 text VRAM |

The UART status uses binary bit fields, not balanced trit positions. Control
register flags likewise use host bit masks. The timer stores an interval but
does not autonomously schedule periodic IRQs; explicit trigger bits can raise
IRQ 0. `k3linux` supplies its own instruction-driven scheduler hook, not a real
100 Hz hardware timer. The GUI launch register acknowledges a request without
launching a Wayland GUI.

The disk has 256 sectors of up to 64 guest words. READ/WRITE copy between a
process-global RAM array and guest base memory. `k3_io_disk_attach` only remembers
a path; it does not load or persist it, and SYNC does not write a host disk.
The demo ROMFS uses 16-word sectors and is not wired to this RAM disk backend.
User mode cannot access supervisor devices, including through physical aliases.
DMA is translated and checked against RAM R/W permissions before any transfer. Devices and custom registrations are
process global. IRQ_CTRL also has a legacy bit-8 mask/IRQ-7-clear overlap that
needs an ABI decision before hardware implementation.
