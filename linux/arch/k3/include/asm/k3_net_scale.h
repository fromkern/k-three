/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NET_SCALE_H
#define K3_NET_SCALE_H
#include <asm/k3_math54.h>

/* The multiplier is a fixed-point fraction with a base-two
 * denominator. Multiply in native T54, then divide numerically. */
static inline __k3_u54 k3_net_scale(unsigned long units, unsigned long mult,
				       unsigned int shift)
{
	__k3_u54 amount = { units, 0 }, factor = { mult, 0 };
	__k3_u54 ns;

	if (shift >= 64)
		__builtin_trap();
	k3_u54_mul_wrap(&amount, &factor, &ns);
	while (shift >= 32) {
		k3_u54_div_word(&ns, 4294967296UL);
		shift -= 32;
	}
	if (shift) {
		unsigned long divisor = 1;

		while (shift--)
			divisor *= 2;
		k3_u54_div_word(&ns, divisor);
	}
	return ns;
}

#endif
