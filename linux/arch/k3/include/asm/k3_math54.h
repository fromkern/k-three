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
#endif
