/* SPDX-License-Identifier: EUPL-1.2 */
#include <k3/math.h>

/* Euclidean division works over the native natural word domain. Linux's
 * binary Stein/ffs implementation cannot use ternary shifts unchanged. */
unsigned long k3t_gcd(unsigned long first, unsigned long second)
{
    while (second != 0) {
        unsigned long remainder = first % second;
        first = second;
        second = remainder;
    }
    return first;
}
