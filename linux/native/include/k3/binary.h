/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_BINARY_H
#define K3_BINARY_H
#include <asm/types.h>
/* Explicit binary-format boundary. Width is 1, 2, 4 or 8 octets; endian is
 * 0 little, 1 big. Two native cells contain low32/high32 mathematical values,
 * each 0..4294967295. Signed field octets retain their external bit pattern.
 * Invalid inputs return zero without writing output. Output cells must not
 * overlap the input span. Native scalar arithmetic/ABI remains ternary.
 */
int k3t_binary_decode(const unsigned char *octets, int width, int endian, int *limbs);
int k3t_binary_encode(int low, int high, int width, int endian, unsigned char *octets);
#endif
