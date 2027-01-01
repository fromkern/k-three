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
| 6019 | Persistent disk attached (1) or RAM only (0) |
| 6020..6025 | Disk sector/DMA/count/command/status/capacity |
| 6026..6029 | Text display control, dimensions, GUI request stub |
| 6030..6129 | 20-by-5 text VRAM |
| 6130..6132 | Pixel width, height and 27 colors, read only |
| 6133 | Linear pixel cursor, 0 through width × height |
| 6134 | Pixel data, auto-increment on read or write |
| 6135..6138 | Rectangle x, y, width and height, write only |
| 6139 | Write a color to fill the rectangle |
| 6140 | Write 1 to present. Read 1 for a sink, 0 if absent or -1 after a failed transfer |
| 6141 | K3NIC attachment, read 1 for an attached frame transport or 0 when absent |
| 6142 | Append one transmit octet, write only |
| 6143 | Write the exact buffered length to submit, or 0 to cancel. Read 1 for success, 0 for idle or -1 for failure |
| 6144 | Poll remaining receive length or write 0 to discard the latched frame |
| 6145 | Consume one receive octet, read only |
| 6146 | K3Crypto attachment, 1 if configured and 0 otherwise |
| 6147 | Append one input octet or consume one result octet |
| 6148 | Write an operation number, or 0 to reset. Read remaining result length, or -1 on failure |

## K3NIC Ethernet

The device accepts Ethernet frames of 14 to 1514 octets without preamble
or FCS. Each octet occupies one T27 word valued 0 through 255. The guest
pads short outgoing frames. A transmit length mismatch faults without
consuming the buffer. A completed submission consumes it on either success
or transport failure. Polling 6144 latches one frame if none is pending.
It returns 0 when idle and -1 for a malformed datagram or transport error.
Reading an empty data port faults. Reset detaches both directions.

K3VM accepts a connected Unix datagram socket via `--net-fd N`, with
N at least 3. Reads and writes are nonblocking. Each datagram contains
one complete frame. The socket is independent of the framebuffer sink.
Only attach a trusted peer. The [KNet guest driver](../../linux/NETWORKING.md)
implements ARP, routing and transport checks in supervisor code.

## K3Crypto primitive accelerator

The optional [reference device](../../tools/k3crypto.py) receives one
operation at a time on a private connected Unix seqpacket descriptor
(`--crypto-fd N`). The kernel serializes access. Reset before each request,
write up to 24,576 octets at 6147 and submit at 6148. Read the length
before consuming the result. Reset on every exit. Invalid data, commands,
overruns and reads past the result fault. A transport failure retires the
channel. Each local packet begins with the operation number on request
or a success flag on reply. A failed request has no result bytes.

The [KNET_CRYPTO ABI](../../linux/arch/k3/include/uapi/asm/k3_crypto.h)
uses native pointers and word counts. Only primitive operands use octets.
In the table, a field is a two-octet big-endian length followed by the
specified number of octets.

| Op | Input | Output |
|---|---|---|
| 1 | Empty | 32 OS random octets |
| 2 | X25519 private key | Raw public key |
| 3 | X25519 private key and peer public key | Shared secret |
| 4 | Message | SHA-256 digest |
| 5 | 32-octet key and message | HMAC-SHA256 |
| 6, 7 | AES-128 key, 12-octet nonce, nonempty AAD field, payload | GCM seal or authenticated open, 16-octet tag appended on seal |
| 8 | DNS name field, then up to eight DER certificate fields, leaf first | Verified leaf SubjectPublicKeyInfo in DER |
| 9 | Scheme (1 for P-256 ECDSA, 2 for RSA-PSS), public key field, signature field, message | Empty on successful SHA-256 signature verification |

The device is trusted with keys and plaintext. The Python backend uses the
host clock and trust bundle. It has no connection or TLS session state.
See [Trinitas HTTPS](../../linux/NETWORKING.md#https) for guest behavior.

## Graphics framebuffer

The supervisor addresses one pixel per T27 access. Row zero is at the top.
Color indices are `9R + 3G + B` with each channel in 0..2. Reset selects
324×216 (69,984 pixels). Passing `--framebuffer-wide` to K3VM selects
486×324 (157,464 pixels) before boot. All pixels start black. The cursor stops one past the last pixel. Further
data accesses fault until repositioned. A fill requires positive extents
fully inside the display and leaves the cursor unchanged. Invalid register
accesses fault without drawing.

K3VM's optional `--framebuffer-fd N` accepts an inherited writable descriptor
at least 3. Each present sends one row-major frame of width × height
octet-valued indices at this host boundary. Frame writes can block until the consumer
reads them. The display receives no guest pointers or drawing commands.
The text device and UART remain independent.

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

The controller accepts sectors 0 through 6560 and lengths of 1 to 64 native
words. Command 1 reads into guest RAM and 2 writes from RAM. Status is zero
on completion or -1 on failure. A standalone write commits immediately.
Command 4 begins a transaction. Reads see staged writes until command 3
commits the entire transaction or 5 aborts it. Nested transactions fail.
Reset drops uncommitted writes. `k3vm --disk PATH` retains committed data
across resets and processes. Without it the disk resets to zero.
See [T27FS and K3D](38-t27fs.md). The demo ROMFS has a separate 16-word format.
User mode cannot access supervisor devices, including through physical aliases.
DMA is translated and checked against RAM R/W permissions before any transfer. Devices and custom registrations are
process global. IRQ_CTRL also has a legacy bit-8 mask/IRQ-7-clear overlap that
needs an ABI decision before hardware implementation.
