/* SPDX-License-Identifier: GPL-2.0-only */
#include <asm/k3_random.h>

#define K3_RANDOM_MAX 7625597484986UL

int k3_random_binary32_candidate(const unsigned char *octets, unsigned long *out)
{
    int i = 0, value = 0, weight = 1;
    while (i < 4) {
        int byte = octets[i];
        if (byte > 255)
            return -1;
        value += byte * weight;
        if (i < 3)
            weight *= 256;
        i++;
    }
    *out = value;
    return 1;
}

int k3_random_word_candidate(const unsigned char *octets, unsigned long *out)
{
    int i = 0;
    while (i < 6) {
        if (octets[i] > 255)
            return -1;
        i++;
    }
    /* Uniform 43-bit candidate: modulo 8 of an octet is unbiased. Reject
     * candidate >=3^27 before any overflowing native-word addition. */
    int top = octets[5] % 8;
    if (top == 7)
        return 0;
    int low = 0, weight = 1;
    i = 0;
    while (i < 5) {
        low += octets[i] * weight;
        if (i < 4)
            weight *= 256;
        i++;
    }
    unsigned long high = (unsigned long)top * 1099511627776UL;
    if ((unsigned long)low > K3_RANDOM_MAX - high)
        return 0;
    *out = high + (unsigned long)low;
    return 1;
}

int k3_random_below_candidate(unsigned long sample, unsigned long ceil,
                             unsigned long *out)
{
    if (!ceil)
        return -1;
    /* R is not representable as an unsigned word; R mod ceil is computed
     * without wrapping R to zero. Accepted population is divisible by ceil. */
    unsigned long threshold = (K3_RANDOM_MAX % ceil + 1) % ceil;
    if (sample < threshold)
        return 0;
    *out = sample % ceil;
    return 1;
}

int k3_random_binary32_below_candidate(unsigned long sample, unsigned long ceil,
                                      unsigned long *out)
{
    if (!ceil || ceil > 4294967296UL || sample > 4294967295UL)
        return -1;
    unsigned long threshold = 4294967296UL % ceil;
    if (sample < threshold)
        return 0;
    *out = sample % ceil;
    return 1;
}

/* Native C byte domain has 3^9 states. Three complete copies of that
 * population fit in 2^16; reject the unmatched prefix, not modulo bias. */
int k3_random_tryte_candidate(const unsigned char *octets, unsigned char *out)
{
    if (octets[0] > 255 || octets[1] > 255)
        return -1;
    int sample = octets[0] + 256 * octets[1];
    if (sample < 6487)
        return 0;
    *out = sample % 19683;
    return 1;
}
