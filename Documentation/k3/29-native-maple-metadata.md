# Native Maple metadata

Patch 0027 separates the tree height from Boolean flags. Height occupies one
native word and retains upstream's ordinal range 0..31. Native flag constants
are Boolean trit masks, declared in `asm/k3_maple.h`:

| Flag | Native value |
|---|---:|
| Allocation ranges | 1 |
| RCU mode | 3 |
| IRQ lock | 6561 |
| BH lock | 19683 |
| External lock | 26244 |
| Allocation wrapped | 177147 |

The external-lock selector is the union of its IRQ/BH positions. Clearing a
flag uses the validated native Boolean-word helper. Height initialization,
updates, duplication and destruction use the separate field. Single-cell
volatile height accesses preserve the upstream writer-lock requirement; they
are not RCU barriers or a coherent snapshot of several fields. Original tree
locks and root publication calls remain in place.

Targeted native tests cover all 32 combinations of the five independent flag
positions and all 32 heights, with flag removal preserving height. Invalid
height writes trap. Full tree execution and concurrency are not verified.

## Remaining tagged-pointer port

Upstream still packs enode types, parent slots, root markers and null/error
states using binary masks and assumes 256-byte node alignment. These operations
are not native T27 operations. They remain an explicit porting blocker; passing
the header's flag operations does not establish a functioning Maple Tree.

A coherent native implementation must first supply real power-of-three type,
member, array, global and stack alignment in the compiler and allocator. A
three-word-aligned tree and 729-word-aligned nodes could carry native radix-three
metadata in their actual unused address residues. Such a representation must
use native unsigned arithmetic, retain one-word pointer publication, validate
all type/slot encodings, and round-trip addresses in both encoding halves.
This is a proposed next implementation, not an implemented allocator contract.
The current compiler only implements one-word C object alignment.

Root/data discrimination, removed-node self-parent markers, XArray helper uses,
error encoding, duplication, allocator/cache sizes and RCU reader rechecks must
be ported together. Merely replacing `~mask`, rounding an arbitrary pointer or
changing node constants would lose addresses or break publication contracts.
No binary integer ABI or assumption of spare high address bits is permitted.
