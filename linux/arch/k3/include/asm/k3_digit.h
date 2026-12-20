/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_DIGIT_H
#define K3_DIGIT_H

static inline int k3_digit_value(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return 16;
}

#endif
