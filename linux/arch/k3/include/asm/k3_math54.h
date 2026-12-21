/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_NATIVE_MATH54_H
#define K3_NATIVE_MATH54_H
#include <asm/k3_div54.h>
/* Natural radix-3^27 limbs, not fixed-format u64 records. All operands are
 * read before output. False means the exact result does not fit 54 trits;
 * output is then unchanged. Output may alias any input.
 * Division by 3^shift truncates down, including shifts >=108 yielding zero.
 * The multiply/add intermediate retains all 108 trits, without wrapping. */
_Bool k3_u54_muladd_shr(const __k3_u54 *a,const __k3_u54 *b,
                       const __k3_u54 *add,unsigned long shift,__k3_u54 *out);
/* Truncate only after shifting the full product plus addend. */
void k3_u54_muladd_shr_wrap(const __k3_u54 *a,const __k3_u54 *b,
                       const __k3_u54 *add,unsigned long shift,__k3_u54 *out);
/* Natural multiplication modulo 3^54. Output may alias either input. */
void k3_u54_mul_wrap(const __k3_u54 *a, const __k3_u54 *b, __k3_u54 *out);
/* Full 108-trit product divided by a natural 54-trit divisor. Same checked
 * output/alias rules; zero divisor traps. No premature product truncation. */
_Bool k3_u54_muldiv(const __k3_u54 *a,const __k3_u54 *b,
                   const __k3_u54 *divisor,__k3_u54 *out);
enum k3_div_round { K3_DIV_DOWN, K3_DIV_UP, K3_DIV_NEAREST };
/* Nearest ties round upward. No n+d-1 or n+d/2 overflow-prone addition. */
void k3_u54_div_round(const __k3_u54 *n,const __k3_u54 *d,
                      enum k3_div_round mode,__k3_u54 *out);
_Bool k3_u54_add(const __k3_u54 *a, const __k3_u54 *b, __k3_u54 *out);
int k3_s54_compare(const __k3_s54 *a, const __k3_s54 *b);
/* Checked a + (subtract ? -b : b) + trit, single final range check.
 * False preserves out. Invalid trits trap. */
_Bool k3_s54_combine(const __k3_s54 *a, const __k3_s54 *b,
                      _Bool subtract, int trit, __k3_s54 *out);
#endif
