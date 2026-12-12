/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_DIV54_H
#define K3_NATIVE_DIV54_H
#include <asm/types.h>
/* Native radix-3^27 limbs, not binary u64 fields. Division truncates toward
 * zero; remainder has the dividend's sign. Zero divisors trap. Inputs are
 * loaded before outputs, so outputs may alias inputs (but not each other).
 */
/* Divide (high*3^54 + low) by d. False means quotient overflow, with
 * q/r unchanged; zero divisor traps. Inputs may alias distinct q/r outputs. */
_Bool k3_u108_divmod(const __k3_u54 *high,const __k3_u54 *low,
                    const __k3_u54 *d,__k3_u54 *q,__k3_u54 *r);
void k3_u54_divmod(const __k3_u54 *n, const __k3_u54 *d,
                  __k3_u54 *q, __k3_u54 *r);
void k3_s54_divmod(const __k3_s54 *n, const __k3_s54 *d,
                  __k3_s54 *q, __k3_s54 *r);
unsigned long k3_u54_div_word(__k3_u54 *n, unsigned long divisor);
#define do_div(n, base) k3_u54_div_word(&(n), (base))
#endif
