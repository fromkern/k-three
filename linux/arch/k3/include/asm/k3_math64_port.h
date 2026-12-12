/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_MATH64_PORT_H
#define K3_MATH64_PORT_H
#include <asm/k3_math54.h>
/* Linux u32/u64 are explicit external-format records on T27. Internal
 * arithmetic must use native words or the radix-3^27 pointer APIs above.
 * Reject every unported by-value API at its use, rather than invent a binary
 * scalar ABI, discard high trits or emit an unresolved success-shaped body. */
#define K3_MATH64_PORT_REQUIRED(name) ({ _Static_assert(0,"math64: port " #name " to native words or k3_u54 pointer arithmetic; u32/u64 are format records"); 0; })
#define DIV64_U64_ROUND_CLOSEST(...) K3_MATH64_PORT_REQUIRED(DIV64_U64_ROUND_CLOSEST)
#define DIV64_U64_ROUND_UP(...) K3_MATH64_PORT_REQUIRED(DIV64_U64_ROUND_UP)
#define DIV_S64_ROUND_CLOSEST(...) K3_MATH64_PORT_REQUIRED(DIV_S64_ROUND_CLOSEST)
#define DIV_U64_ROUND_CLOSEST(...) K3_MATH64_PORT_REQUIRED(DIV_U64_ROUND_CLOSEST)
#define DIV_U64_ROUND_UP(...) K3_MATH64_PORT_REQUIRED(DIV_U64_ROUND_UP)
#define __iter_div64_u64_rem(...) K3_MATH64_PORT_REQUIRED(__iter_div64_u64_rem)
#define __iter_div_u64_rem(...) K3_MATH64_PORT_REQUIRED(__iter_div_u64_rem)
#define div64_long(...) K3_MATH64_PORT_REQUIRED(div64_long)
#define div64_s64(...) K3_MATH64_PORT_REQUIRED(div64_s64)
#define div64_u64(...) K3_MATH64_PORT_REQUIRED(div64_u64)
#define div64_u64_rem(...) K3_MATH64_PORT_REQUIRED(div64_u64_rem)
#define div64_ul(...) K3_MATH64_PORT_REQUIRED(div64_ul)
#define div_s64(...) K3_MATH64_PORT_REQUIRED(div_s64)
#define div_s64_rem(...) K3_MATH64_PORT_REQUIRED(div_s64_rem)
#define div_u64(...) K3_MATH64_PORT_REQUIRED(div_u64)
#define div_u64_rem(...) K3_MATH64_PORT_REQUIRED(div_u64_rem)
#define iter_div_u64_rem(...) K3_MATH64_PORT_REQUIRED(iter_div_u64_rem)
#define mul_s64_u64_shr(...) K3_MATH64_PORT_REQUIRED(mul_s64_u64_shr)
#define mul_u32_u32(...) K3_MATH64_PORT_REQUIRED(mul_u32_u32)
#define mul_u64_u32_add_u64_shr(...) K3_MATH64_PORT_REQUIRED(mul_u64_u32_add_u64_shr)
#define mul_u64_u32_div(...) K3_MATH64_PORT_REQUIRED(mul_u64_u32_div)
#define mul_u64_u32_shr(...) K3_MATH64_PORT_REQUIRED(mul_u64_u32_shr)
#define mul_u64_u64_div_u64(...) K3_MATH64_PORT_REQUIRED(mul_u64_u64_div_u64)
#define mul_u64_u64_shr(...) K3_MATH64_PORT_REQUIRED(mul_u64_u64_shr)
#define roundup_u64(...) K3_MATH64_PORT_REQUIRED(roundup_u64)
#endif
