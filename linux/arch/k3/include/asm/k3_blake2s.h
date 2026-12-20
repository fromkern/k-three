/* SPDX-License-Identifier: GPL-2.0 OR MIT */
#ifndef K3_BLAKE2S_H
#define K3_BLAKE2S_H
/* The standardized BLAKE2s lanes are residues modulo 2^32. A T27
 * register holds three summed lanes without overflow. Inputs and
 * outputs remain validated little-endian octets, never native words. */
#define K3_B2_MOD 4294967296L
/* BLAKE2S_IV0 XOR the unkeyed 32-octet parameter block 0x01010020. */
#define K3_B2_POOL_IV0 0x6B08E647L
static inline long k3_b2_xor(long a, long b)
{
    /* Read the two lanes from the most significant position. Doubling
     * and reducing avoids three general T27 divisions per input bit. */
    long left = a, right = b, x = 0;
    for (int i = 0; i < 32; i++) {
        int l = left >= 2147483648L;
        int r = right >= 2147483648L;
        left += left;
        right += right;
        left -= 4294967296L * l;
        right -= 4294967296L * r;
        x = x + x + (l != r);
    }
    return x;
}
static inline long k3_b2_rotate(long x, long divisor)
{
    return x / divisor + (x % divisor) * (K3_B2_MOD / divisor);
}
static inline long k3_b2_load(const u8 *src)
{
    long lane = 0;
    for (int i = 3; i >= 0; i--) {
        unsigned int octet = src[i].octets[0];
        if (octet > 255)
            __builtin_trap();
        lane = lane * 256 + octet;
    }
    return lane;
}
#endif
