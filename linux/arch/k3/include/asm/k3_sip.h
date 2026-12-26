/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_SIP_H
#define K3_SIP_H
#include <asm/k3_blake2s.h>

/* Shared SipHash permutation. Keep numeric limbs inside the algorithm
 * boundary. A T27 address fits one complete message lane. */
struct k3_sip_lane { long lo, hi; };
#define K3_SIP_INIT { {0x70736575L, 0x736f6d65L}, {0x6e646f6dL, 0x646f7261L}, \
                           {0x6e657261L, 0x6c796765L}, {0x79746573L, 0x74656462L} }

static inline struct k3_sip_lane k3_sip_cell(unsigned long word)
{
    return (struct k3_sip_lane){word % K3_B2_MOD, word / K3_B2_MOD};
}

static inline void k3_sip_xor(struct k3_sip_lane *a, struct k3_sip_lane b)
{
    a->lo = k3_b2_xor(a->lo, b.lo);
    a->hi = k3_b2_xor(a->hi, b.hi);
}

/* radix is 2 to the rotation distance. Split before multiplying
 * to keep every intermediate below two 32-bit lanes added together. */
static inline void k3_sip_step(struct k3_sip_lane *a, struct k3_sip_lane *b,
                               long radix, bool swap)
{
    long sum = a->lo + b->lo;
    long high = (a->hi + b->hi + sum / K3_B2_MOD) % K3_B2_MOD;
    long low = sum % K3_B2_MOD;
    long cut = K3_B2_MOD / radix;
    long left = (b->lo % cut) * radix + b->hi / cut;
    long right = (b->hi % cut) * radix + b->lo / cut;
    b->lo = k3_b2_xor(left, low);
    b->hi = k3_b2_xor(right, high);
    a->lo = swap ? high : low;
    a->hi = swap ? low : high;
}

static inline void k3_sip_round(struct k3_sip_lane *s)
{
    k3_sip_step(&s[0], &s[1], 8192, true);
    k3_sip_step(&s[2], &s[3], 65536, false);
    k3_sip_step(&s[0], &s[3], 2097152, false);
    k3_sip_step(&s[2], &s[1], 131072, true);
}
#endif
