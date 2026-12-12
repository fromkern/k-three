# Native wide arithmetic

T27 uses native 27-trit words and `__k3_u54` records with two natural limbs,
`low + high * 3^27`. These records are distinct from fixed-format `u32/u64`
octet records. No compiler scalar width, calling convention or ISA opcode is
changed. Wide inputs and outputs use explicit pointers.

| Interface | Exact operation |
|---|---|
| `k3_u108_divmod` | Divide `high * 3^54 + low` by a 54-trit divisor |
| `k3_u54_muladd_shr` | Floor `(a*b+add) / 3^shift`, retaining the full product |
| `k3_u54_muldiv` | Floor `(a*b)/divisor`, without truncating the product |
| `k3_u54_div_round` | 54-trit division rounded down, up or nearest |

Checked quotient/product interfaces return false when the result does not fit
54 trits and leave outputs unchanged. Successful outputs may alias inputs;
quotient and remainder outputs must be distinct. Multiword outputs are not
atomic snapshots; callers serialize shared storage. Zero divisors trap. Nearest
rounding ties go upward. Rounding uses the remainder comparison `r >= d-r`,
avoiding overflow-prone additions to the numerator. Scaling by 108 or more
trits produces zero, including very large unsigned shift counts.

Multiplication uses six natural 9-trit chunks per operand and twelve product
chunks. Accumulations fit a signed native word; carries are normalized before
scaling or division. Encoding/decoding corrects the VM's nearest-rounded shift
to obtain natural chunk quotients and residues. Packing uses balanced chunks
so no signed intermediate crosses the 27-trit range. Long division starts with
the high half as remainder and explicitly checks quotient overflow first.
Existing unsigned and signed 54-trit division APIs remain available.

## Kernel integration and limits

Patch 0029 selects these native interfaces from actual `linux/math64.h` and
`vdso/math64.h`. Unported legacy by-value arithmetic calls produce explicit
compile-time diagnostics. They do not become binary scalar aliases, stubs or
linkable placeholder implementations. Callers must use native words or the
native wide pointer interfaces and handle checked overflow. Signed scaled
multiplication and the complete legacy caller set remain unported.

Configured Kbuild compiles the real arithmetic object. The component guest
includes both patched upstream headers and executes the exact Kbuild objects
at two address placements. Independent Python integer oracles cover high
products, carries, trit/chunk/limb shift boundaries, quotient overflow, output
aliasing, zero divisors and rounding. Existing signed/unsigned division tests
retain their original coverage and limits.

The old math64 binary-literal lexer failure is passed. Real prepare/rq-offsets
next reaches `time64.h`'s binary limits and unsigned-long-long assumptions.
That requires a coherent native time representation; merely reducing timestamp
width would change clock range and rollover behavior. Complete task-layout
compilation still rejects unsupported function attributes. These checks do not
establish a complete kernel build, native timekeeping or Linux boot.
