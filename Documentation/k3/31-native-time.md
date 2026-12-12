<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Native Linux time on T27

Patch 0030 selects the architecture time interfaces in upstream Linux 6.18.67.
Internal timestamps use the existing two-word balanced `__k3_s54` layout.
For radix R = 3^27, a signed value is high × R + low, with each limb in
[-3812798742493, 3812798742493]. Both extrema are representable and negatable.

| Type | Unit and storage |
| --- | --- |
| `time64_t` | Two signed balanced words of seconds |
| `timeu64_t` | Two natural radix-R words, used for unsigned intervals |
| `ktime_t` | Two signed balanced words of nanoseconds |
| `struct timespec64` | Two seconds words and one signed long fraction |
| Native UAPI `struct __kernel_timespec` | Same three-word extent, distinct type |
| External `__s64` timestamp field | Eight checked octets, least significant first |

## Arithmetic and contracts

Pass aggregates by pointer. The native APIs in `asm/k3_time54.h` and
`asm/k3_ktime.h` read inputs before writing an output, which may alias an input.
Callers must synchronize multiword publications and reads. There is no atomic
snapshot guarantee.

- `k3_s54_combine` checks the final high carry after adding or subtracting
  both limbs and a trit. Combining the fractional carry or borrow in the same
  operation allows exact answers at the limits of the seconds range.
- `k3_ns_to_timespec64` uses signed 54-trit division and corrects negative
  remainders to floor seconds. For example, -1 ns becomes (-1, 999999999).
  `k3_set_normalized_timespec64` accepts a signed 54-trit nanosecond offset.
- Addition, subtraction and conversion to nanoseconds require a fraction
  in [0, 1000000000). Violations trap. Checked arithmetic returns false and
  preserves the destination on overflow. For nonnegative operands,
  `k3_timespec64_add_safe` saturates to (maximum seconds, 0).
- `k3_timespec64_add_ns` divides the entire unsigned interval before adding
  the existing fraction. This replaces the old iterative binary division and
  avoids overflow at the maximum natural interval.
- Linux comparison orders seconds first, then subtracts normalized fractions.
  Negative times are representable even though `timespec64_valid` rejects
  pre-epoch timestamps. Strict validity excludes seconds at or above
  L = floor((3^54 - 1) / (2 × 10^9)) = 29074868501520029. Setting the clock
  also reserves 30 × 365 days of uptime.
- `k3_timespec64_to_ns` follows the upstream whole-second saturation policy
  at both +L and -L, including equality. Consequently the extreme seconds
  bands need not round-trip. Inside those thresholds, scaling reuses the
  108-trit product and signed addition. Ktime division to milliseconds and
  microseconds truncates toward zero.
- Only `asm/k3_time_wire.h` converts a signed two's-complement timestamp
  field to or from the native value. The units stay unchanged. Values outside
  [-2^63, 2^63 - 1] and malformed octets fail without modifying the output.

## Verification and scope

`make time54-test` and `make time54-debug` compare native VM execution against
Python integers at two link addresses. They cover carry cancellation, ordering,
normalization, negative values, saturation, invalid inputs and external format
limits. The configured component harness includes the patched Linux time64
header and executes the actual Kbuild time objects.

The pointer APIs require explicit migration of by-value callers. Generic
timekeeping, timer queues, clock sources, syscall copying and vDSO execution
remain unverified. [Fixed direct record returns](32-native-printk-sched.md)
are supported. Indirect record returns, kernel-specific printf extensions,
module linking and reclaiming init sections remain open.
