# K-THREE ISA v1 — local reference implementation

This specification describes `core/isa.c`, `core/vm.c` and `tools/k3asm.c` after
the 27-trit migration. It supersedes the former ISA v0 document. It is an
experimental software contract, not an RTL specification or a Linux ABI.

## Values and addresses

A word has 27 balanced trits, each -1, 0 or +1. Its value is
`sum(t[i] * 3^i)` for `i = 0..26`; `t[0]` is least significant.
The exact range is `[-3812798742493, +3812798742493]`. A tryte has nine trits
and range `[-9841, +9841]`; slots 0, 1, 2 are the low, middle, high trytes.
There are eight 27-trit registers `r0..r7`, all writable.

The logical and physical word namespaces are `0..7625597484986` (3^27 words).
Host addresses and PC/return/trap fields are uint64_t. Register pointer conversion
is `a=v` for v>=0, and `a=3^27+v` otherwise; the inverse subtracts 3^27 from
addresses above K3_WORD_MAX. Every register value has one canonical address.

LOAD/STORE and control transfers use word addresses. LDT/STT with immediate zero
retain linear tryte addresses, decoded through the same register conversion;
that form reaches 3^27 trytes. With immediate 1..3 they instead use B as a full
word pointer and select slot immediate-1, reaching all three trytes of every
word. The assembler exposes this as `LDT/STT A, [B], #slot`, slot 0..2. Other
immediate values are illegal. Opcode assignments and instruction width are unchanged.

The reference MMU uses 729-word pages and sparse `(ASID, virtual page)` mappings
to physical page numbers. R/W/X apply to supervisor and user accesses; user mode
also needs USER. The initial ASID 0 identity map covers nine pages for old small
programs. Unmapped accesses fault. Mapped pages read as zero until a write
allocates backing. Last-reference unmap releases backing; address spaces share
physical data only through explicit mappings. Secondary spaces must be explicitly
mapped before loading, avoiding implicit identity aliases between processes.

PC increment beyond the final address leaves an invalid one-past sentinel;
the next fetch faults. LI at the final word faults on its missing literal.
Branches and host checked address addition reject underflow/overflow; they never
wrap. HALT at the final word succeeds. Signed ADD/SUB retain overflow traps;
software must not assume pointer arithmetic wraps across the signed boundary.
Assembler CALL rejects an unrepresentable return address.

`core/vm.h` exposes supervisor-only map/unmap/protect, address-space controls
and allocation limits. This is a functional **host-managed reference MMU**, not
a guest page-table walker or completed RTL hardware. No new privileged opcode is
introduced. The proposed guest control interface remains a Linux/RTL design task.

Fetch, LI literals, word/tryte operations, translated DMA, loaders, debugger and
host syscall RAM buffers use the unified memory interface. A page fault records
virtual/physical addresses, access, mode, ASID and cause (address, unmapped,
permission, host limit, device). Successful handler fetches preserve that record.
The trap's saved context includes the interrupted ASID; entry selects the configured
handler ASID, and ERET restores the saved ASID/PC/mode/IRQ mask.

Physical device ranges are checked after translation, including through aliases.
They are supervisor R/W and never executable by default. RAM buffer/DMA APIs
reject device ranges. Side-effect-free debugger reads respect page R and mode
and do not invoke MMIO callbacks. Inclusive user bounds remain an additional
optional restriction, with default bounds spanning the full namespace.

## Encoding

All instructions occupy one 27-trit word, except `LI`, which consumes an
additional full-word literal. There is no automatic v0 instruction conversion.

| Trit positions | Field | Encoding |
|---|---|---|
| 0..3 | Opcode | Four ordinary base-3 digits, numerical opcode 0..80 |
| 4..5 | A | Two ordinary base-3 digits, register index 0..8 |
| 6..7 | B | Same |
| 8..9 | C | Same |
| 10..26 | Immediate | Signed balanced 17-trit integer, -64570081..+64570081 |

For opcode/register fields a digit `d` is stored as trit `d - 1`.
For the immediate field the trits have their ordinary balanced values.
Register index 8 is illegal only when the opcode uses that field; unused fields
are ignored. Opcodes 29..80 are reserved and trap as illegal instructions.
`ERET` (25) and `SETVEC` (26) are implemented, not reserved.

## Instructions

`A`, `B`, `C` below name register fields. Immediate arithmetic and comparisons
use the signed 17-trit immediate; `LI` uses the full 27-trit literal. Examples
use the assembler's register syntax.

| Code | Syntax | Effect |
|---|---|---|
| 0 | `NOP` | Advance |
| 1 | `HALT` | Halt; illegal in user mode |
| 2 | `MOV A, B` | A = B |
| 3 | `LDI A, #imm` | A = immediate |
| 4 | `ADD A, B, C` | A = B + C |
| 5 | `ADDI A, #imm` | A += immediate |
| 6 | `SUB A, B, C` | A = B - C |
| 7 | `SUBI A, #imm` | A -= immediate |
| 8 | `NEG A, B` | A = -B; exact for symmetric range |
| 9 | `MUL A, B, C` | A = B * C |
| 10 | `CMP A, B, C` | A = sign(B - C), without overflowing subtraction |
| 11 | `SHL A, B, C` | A = B shifted left by C trits |
| 12 | `SHLI A, #imm` | Shift A left by immediate trits |
| 13 | `SHR A, B, C` | A = B shifted right by C trits |
| 14 | `SHRI A, #imm` | Shift A right by immediate trits |
| 15 | `LOAD A, [B]` | Read base word, with optional MMIO callback |
| 16 | `STORE A, [B]` | Write base word, with optional MMIO callback |
| 17 | `JMP A` | PC = A |
| 18 | `BRZ A, offset` | Branch if A == 0 |
| 19 | `BRNZ A, offset` | Branch if A != 0 |
| 20 | `BRN A, offset` | Branch if A < 0 |
| 21 | `BRP A, offset` | Branch if A > 0 |
| 22 | `TRAP #code` | Vector or invoke installed host syscall callback |
| 23 | `LI A, #value` | Read following literal into A; advance by two words |
| 24 | `CMPI A, #imm` | A = sign(A - immediate) |
| 25 | `ERET` | Restore the active trap frame; kernel only |
| 26 | `SETVEC A` | Set vector to logical word address A; kernel only |
| 27 | `LDT A, [B] [, #slot]` | Read a signed tryte, optionally through a full word pointer |
| 28 | `STT A, [B] [, #slot]` | Write a tryte through the selected addressing form |

Branches use `instruction_pc + 1 + offset` and validate the target only when
taken. They do not consume a literal. Memory is not automatically relocated.
`SETVEC` decodes a full-width register pointer; only the host API can disable vectoring with -1.

## Arithmetic and faults

Core arithmetic helpers return wrapped low trits plus carry/high trits when
applicable. VM arithmetic **does not write the destination on overflow**: it
raises `K3_TRAP_OVERFLOW`. Multiplication computes a full 54-trit product using
trit arithmetic; any nonzero high half means overflow. No host 64-bit product
of full-width guest operands is required.

Shifts accept 0..26. Left shift multiplies by powers of three and faults if any
nonzero trit is discarded. Right shift discards low trits: it is division by
`3^k` rounded to nearest, with no ties, not C truncation toward zero.
For example `5 SHR 1 = 2` and `-5 SHR 1 = -2`. No flags register is implemented;
comparisons produce -1, 0, +1 in a register.

Fault reasons are none (0), overflow (1), memory (2), illegal (3), shift (4),
and explicit trap (5). Fetch faults execute no instruction. Other instructions,
including a faulting instruction, increment the counter once. An `LI` plus its
literal counts as one instruction. An exhausted run budget leaves status running.

## Traps, interrupts and return

With no vector, unhandled faults stop with status trapped. For an explicit
`TRAP`, an installed syscall callback can handle it; its resulting VM status
is propagated. With a valid vector, vectoring takes precedence over host syscalls.

The CPU has **one trap context**, not a nested trap stack. Entry saves PC, mode
and IRQ mask, sets kernel mode and masks IRQs. Explicit traps save the following
PC; synchronous faults save the faulting PC. IRQs save the next fetch PC and
record the active IRQ line, trap reason 6 (interrupt) and trap code equal to
that line. The lowest numbered pending enabled IRQ wins.

A synchronous fault while this context is occupied stops the VM with the new
fault reason while preserving the original saved PC/mode. Pending IRQs remain
pending until return, even if a handler explicitly unmasks interrupts. This
fail-stop policy avoids silent context corruption; nested exceptions remain a
future design decision.

`ERET` requires kernel mode and a valid context, restores PC/mode/IRQ mask,
clears the context, active IRQ and trap metadata. Calling it without context
raises an illegal-instruction fault. Handlers must correct a synchronous fault
before returning or execution will fault again. Reset discards the context.
Registers are not automatically saved; handlers must preserve them explicitly.

The optional [supervisor control device](Documentation/k3/12-supervisor-control.md)
can select a trusted kernel stack for user traps/IRQs. In that mode only r7 is
automatically switched/restored; r0..r6 remain software-saved. A privileged
scheduler may edit saved PC/mode/ASID and the saved user SP while a trap context
is active, then ERET into the chosen existing address space. This extends the
reference control protocol without changing instruction encodings.

## Assembler and images

The assembler supports labels, `.equ`, `.include`, `.align`, `.word`, `.space`,
`.string`, decimal/character/balanced literals, and pseudoinstructions:

Includes accept absolute paths and resolve relative paths from the including
file, including nested files. Paths are not truncated to the register/label
operand buffer. Source lines allow up to 1023 bytes excluding LF; an exact
maximum-length final line without LF is accepted. Overlong/unclosed operands,
embedded-NUL include paths and trailing text after quoted directives are errors.
`.align N` aligns the absolute logical PC to a positive N-word boundary and
emits zero data padding. It supports ternary boundaries such as 729 and checks
namespace/image-capacity overflow before emitting anything. Padding is data,
so code must branch over it. The earlier `.org` documentation was incorrect;
no `.org` directive is implemented.

| Source | Expansion |
|---|---|
| `PUSH rN` | `ADDI r7, #-1; STORE rN, [r7]` |
| `POP rN` | `LOAD rN, [r7]; ADDI r7, #1` |
| `JMP label` | `LI r5, target; JMP r5` (three words) |
| `CALL label` | `LI r6, return_pc; LI r5, target; JMP r5` (five words) |
| `RET` | `JMP r6` |
| `CLR rN`, `INC rN`, `DEC rN` | `LDI #0`, `ADDI #1`, `ADDI #-1` |

`CALL` clobbers r5 and r6. Source images assembled with old instruction layouts
must be rebuilt. Ordinary word strings contain one character per **word**.
Use `\e` for escape in assembler strings; octal escapes are not implemented.

Text `.k3` images may start with `@k3-v3 BASE ENTRY` metadata, followed by signed decimal words separated by whitespace/commas,
with `;`, `#` or `//` comments. Without metadata their base and entry are zero.
Binary `.k3b` v3 begins with a fixed 40-byte little-endian header:

| Byte offset | Size | Value |
|---|---|---|
| 0 | 4 | Magic `7f 4b 33 57` |
| 4 | 2 | Version 3 |
| 6 | 2 | Reserved, zero |
| 8 | 8 | Entry logical word address |
| 16 | 8 | Load base logical word address |
| 24 | 8 | Word count |
| 32 | 8 | Payload byte count |

Each trit is encoded `00 = 0`, `01 = +1`, `10 = -1`; `11` is invalid.
Four 54-bit words occupy 27 bytes, with least significant bits first.
Trailing 1..3 words occupy seven bytes each, with two zero high padding bits.
Payload size is `(count / 4) * 27 + (count % 4) * 7`, not a uniformly padded
seven-byte array. The reader checks exact size, encoding, padding, version,
reserved fields and output capacity. There is no checksum, signature or ELF ABI.
The VM/debugger validate entry translation and X permission. Canonical v2
20-byte headers remain readable with 32-bit entry and base zero; writers emit v3.

## Conventions and unresolved scope

Assembly uses r6 as link and r7 as downward stack; software must initialize the
stack. `k3cc` reserves r3 as frame pointer and uses a stack slot for argument five;
see [compiler ABI](Documentation/k3/08-compiler-abi.md). Host syscall numbers
0..39 are immediate codes, with arguments normally r0..r2; Linux scaffolding has
a separate namespace. Neither convention is a finalized general system ABI.

Byte/tryte C pointer units, a guest-visible MMU control protocol and page-table
walker, nested trap frames, per-VM devices, disk persistence, atomic operations
and RTL interfaces remain unresolved. Full-width execution and the reference
MMU are implemented; upstream Linux and native ternary electronics are not.
