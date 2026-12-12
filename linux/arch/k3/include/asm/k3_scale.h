/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_SCALE_H
#define K3_SCALE_H
#include <asm/types.h>
int k3_num_to_str54(char *buf, int size, const __k3_u54 *num, unsigned int width);
int num_to_str(char *buf, int size, unsigned long value, unsigned int width);
unsigned long reciprocal_scale(unsigned long value, unsigned long endpoint);
unsigned long int_sqrt(unsigned long value);
unsigned long k3_sqrt54(const __k3_u54 *value);
__k3_u54 k3_pow54(const __k3_u54 *base, unsigned int exponent);
__k3_u54 int_pow(unsigned long base, unsigned int exponent);
_Bool k3_in_range54(const __k3_u54 *value, const __k3_u54 *start, const __k3_u54 *length);

static inline _Bool k3_in_range27(unsigned long value, unsigned long start,
                                  unsigned long length)
{
    return value - start < length;
}
#endif
