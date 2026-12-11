<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Native wide division, signal types and user copies

The native T27 word, address namespace and scalar calling convention are
unchanged. This stage does not complete upstream prepare or a Linux boot.

## Native 54-trit arithmetic

`asm/k3_div54.h` implements division of the existing native two-limb types.
Unsigned limbs are natural words in `[0,3^27-1]`, with value `low+high*3^27`.
Signed limbs are balanced words, with the same positional value and symmetric
54-trit range. They are distinct from binary `u64` interoperability aggregates.
No `long long`, binary word width or aggregate calling convention is invented.

The real division algorithm consumes 54 ternary digits. A bounded third
remainder limb holds the intermediate carry; each quotient digit requires at
most two subtractions. A limb shift avoids signed intermediate overflow,
including negative results at the representation boundary. Signed division
truncates toward zero and gives the remainder the dividend's sign. Zero divisors
trap. Output pointers may alias inputs, but quotient and remainder outputs must
be distinct. Calls require stable valid native storage.

`do_div` accepts an actual native unsigned 54-trit lvalue and a natural word
divisor. It replaces the numerator with the quotient and returns the remainder;
both arguments are evaluated once. Binary-field aggregates reject. The explicit
pointer interface supports general signed and unsigned 54-by-54 division without
claiming compiler support for aggregate values or multiword C operators.

The independent Python oracle covers 88 unsigned and 164 signed operand pairs,
including full-range extrema, limb boundaries and random inputs. Each pair also
uses overlapping input/output storage and runs at two image placements. Tests
retain the 100-million-instruction limit per execution and check actual traps.

## Native signal storage

The architecture header reuses upstream generic signal declarations with an
explicit native selector. Signal IDs retain the upstream 1..64 numbering;
`sigset_t` has three native flag cells, with 27 logical 0/1-trit flags per cell.
Unused final-cell slots are not additional signal IDs. Native SA flags use
separate powers of three; stack flags follow the same logical representation.
These native flag values are not binary Linux ABI compatibility constants.

Upstream `siginfo` unions, handler types and kernel `sigaction` are reused.
The native signal context has eight register words, word-sized PC/status, mode
and a three-cell saved mask. Actual compiled layouts are: sigset 3 words,
sigaction 5 words, sigcontext 14 words and upstream siginfo storage 128 words.
Signal delivery, restorer code, generic mask algorithms and sigreturn are not
implemented by these layout checks. Historical host simulation declarations
remain in separate guarded headers.

## Compiler and uaccess integration

Function-type typedefs and static inline definitions now retain real native
signatures and internal linkage. Static inline permits an out-of-line internal
body. Only the applicable GNU-inline, unused and non-instrumentation annotations
are accepted in that prefix context. Forced inlining and external inline linkage
still reject. Function pointers can describe aggregate signatures for real
structure layout; invoking an aggregate signature still rejects explicitly.
This allows upstream sigevent metadata without pretending to pass sigval by value.

`_Static_assert` evaluates native constant expressions at file, aggregate and
block scope, including GNU statement expressions and unreachable branches.
Failed/nonconstant assertions reject and preserve prior outputs. No assertion
is replaced with a success macro.

Linux raw user-copy interfaces now call the existing native permission-checked
copy engine. A single-executor user-ASID binding starts unset and fails closed;
a future actual Linux task switch must bind the task's ASID. Copies mask IRQs
while using the reserved supervisor mapping window and restore prior state.
They return uncopied word counts; lengths beyond the signed core count domain
fail with the whole count uncopied. Scalar get/put helpers reject multi-cell
values. Read helpers support qualified source pointers without writing const
local objects. Stable mappings and nonoverlapping physical buffers are required.
Exception-table fault recovery, concurrent remapping and SMP remain unsupported.

The real Kbuild guest harness validates qualified reads, writes, denied writes,
unset ASIDs, zero lengths, address-namespace extent and IRQ restoration at low
and upper-half user addresses. These are reference primitive checks, not proof
of functioning upstream Linux process memory management.

## Actual upstream status

Twelve sectioned architecture/runtime objects compile through configured upstream
Kbuild. Generated bounds and architecture offsets remain real. The guest links
those exact objects and tests division, signal layouts, uaccess and the existing
49 atomic oracle pairs at two image placements.

Full prepare still fails in `kernel/sched/rq-offsets.s`, now at legacy host
`asm/io.h`. Generic page code also exposes incompatible binary PAGE_MASK
assumptions and hardirq packing definitions conflict. Further common-header,
aggregate-code-generation and native scheduler arithmetic work is required;
rq offsets are not fabricated and the target is not bypassed. Full vmlinux,
start_kernel and native Linux userspace are not achieved. Generic sector
rounding that requires aggregate value support explicitly rejects rather than
selecting an invented binary word size or a placeholder function.

The patch preserves other architectures and is checked for byte-exact reversal.
The progress journal and validation artifacts remain local and ignored.

The next [MMIO/page/IRQ stage](24-native-mmio-page-irq.md) replaces the legacy
I/O and geometry blockers, builds eighteen objects and removes the false binary
CPU byte-order selection. Actual prepare now reports unsupported perf binary
bitfield layout; it remains incomplete.
