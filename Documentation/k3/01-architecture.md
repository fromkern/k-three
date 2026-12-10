# Architecture

The implemented ISA has 27-trit words/registers and instructions, with a second
word for LI. Values span ±3812798742493. Eight registers have no hardwired zero.
Seventeen-trit immediates span ±64570081. Opcodes 0..28 retain their assignments.

Both logical and physical namespaces contain 3^27 word addresses. PC and all
address-bearing host fields are 64-bit. Negative register values represent the
upper address half modulo 3^27. Fetch and data use the same sparse 729-word-page
MMU, with R/W/X/USER permissions, separate address spaces and detailed faults.
This is host-managed reference software, not an RTL page walker.

Trytes have nine trits, range ±9841; three form a word. The reference stores each
trit in int8_t, giving 27 data bytes/word. Numeric conversions fit int64_t, but
full products need 54 trits. Packed streams use two bits/trit (54 bits/word).
Theoretical packed capacity is about 51.47 TB; actual mapped/backed host storage
is sparse and limited independently. Initial nine-page mappings are compatibility
bootstrap state, not an execution limit. See ISA.md and the memory report.
