/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_NATIVE_MATH_H
#define K3_NATIVE_MATH_H
#include <k3/types.h>

/* Natural ternary words, 0..3^27-1. Not binary fixed-width protocol fields. */
unsigned long k3t_gcd(unsigned long first, unsigned long second);

#endif
