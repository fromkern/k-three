/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * This is a maximally equidistributed combined Tausworthe generator
 * based on code from GNU Scientific Library 1.5 (30 Jun 2004)
 *
 * lfsr113 version:
 *
 * x_n = (s1_n ^ s2_n ^ s3_n ^ s4_n)
 *
 * s1_{n+1} = (((s1_n & 4294967294) << 18) ^ (((s1_n <<  6) ^ s1_n) >> 13))
 * s2_{n+1} = (((s2_n & 4294967288) <<  2) ^ (((s2_n <<  2) ^ s2_n) >> 27))
 * s3_{n+1} = (((s3_n & 4294967280) <<  7) ^ (((s3_n << 13) ^ s3_n) >> 21))
 * s4_{n+1} = (((s4_n & 4294967168) << 13) ^ (((s4_n <<  3) ^ s4_n) >> 12))
 *
 * The period of this generator is about 2^113 (see erratum paper).
 *
 * From: P. L'Ecuyer, "Maximally Equidistributed Combined Tausworthe
 * Generators", Mathematics of Computation, 65, 213 (1996), 203--213:
 * http://www.iro.umontreal.ca/~lecuyer/myftp/papers/tausme.ps
 * ftp://ftp.iro.umontreal.ca/pub/simulation/lecuyer/papers/tausme.ps
 *
 * There is an erratum in the paper "Tables of Maximally Equidistributed
 * Combined LFSR Generators", Mathematics of Computation, 68, 225 (1999),
 * 261--269: http://www.iro.umontreal.ca/~lecuyer/myftp/papers/tausme2.ps
 *
 *      ... the k_j most significant bits of z_j must be non-zero,
 *      for each j. (Note: this restriction also applies to the
 *      computer code given in [4], but was mistakenly not mentioned
 *      in that paper.)
 *
 * This affects the seeding procedure by imposing the requirement
 * s1 > 1, s2 > 7, s3 > 15, s4 > 127.
 */

#include <asm/k3_prandom.h>
#include <asm/k3_random.h>

static int load32(const __u32 *record)
{
    unsigned long value = 0;
    if (k3_random_binary32_candidate(record->octets,&value) != 1) __builtin_trap();
    return value;
}
static void store32(__u32 *record,int value)
{
    int i = 0;
    while (i < 4) { record->octets[i] = value % 256; value /= 256; i++; }
}
/* Binary operations belong only to the named LFSR algorithm boundary.
 * All intermediates fit a signed native word; no target bitwise alias is used. */
static int xor32(int a,int b)
{
    int out = 0, weight = 1, bit = 0;
    while (bit < 32) {
        if (a % 2 != b % 2) out += weight;
        a /= 2; b /= 2;
        if (bit < 31) weight *= 2;
        bit++;
    }
    return out;
}
static int left32(int value,int count)
{
    while (count) {
        if (value >= 2147483648) value -= 2147483648;
        value *= 2; count--;
    }
    return value;
}
static int taus(int value,int clear,int left,int mix,int right)
{
    int scale = 1, i = 0;
    while (i < clear) { scale *= 2; i++; }
    int first = left32(value / scale * scale,left);
    int second = xor32(left32(value,mix),value);
    scale = 1; i = 0;
    while (i < right) { scale *= 2; i++; }
    return xor32(first,second / scale);
}
void k3_prandom_seed_state(struct rnd_state *state,const __u64 *seed)
{
    __u32 low,high;
    int i = 0;
    while (i < 4) { low.octets[i] = seed->octets[i]; high.octets[i] = seed->octets[i+4]; i++; }
    int lo = load32(&low), hi = load32(&high);
    int value = xor32(xor32(hi,left32(lo,10)),lo);
    store32(&state->s1,value < 2 ? value + 2 : value);
    store32(&state->s2,value < 8 ? value + 8 : value);
    store32(&state->s3,value < 16 ? value + 16 : value);
    store32(&state->s4,value < 128 ? value + 128 : value);
}
void k3_prandom_u32_state(struct rnd_state *state,__u32 *out)
{
    if (out == &state->s1 || out == &state->s2 || out == &state->s3 || out == &state->s4) __builtin_trap();
    int a = load32(&state->s1), b = load32(&state->s2);
    int c = load32(&state->s3), d = load32(&state->s4);
    a = taus(a,1,18,6,13); b = taus(b,3,2,2,27);
    c = taus(c,4,7,13,21); d = taus(d,7,13,3,12);
    int value = xor32(xor32(a,b),xor32(c,d));
    store32(&state->s1,a); store32(&state->s2,b);
    store32(&state->s3,c); store32(&state->s4,d);
    store32(out,value);
}
/* lib/random32.c uses four independent seeds and ten warm-up steps.
 * Keep deterministic state expansion separate from the entropy source. */
void k3_prandom_initialize_full(struct rnd_state *state,const __u32 *seeds)
{
    int a = load32(&seeds[0]), b = load32(&seeds[1]);
    int c = load32(&seeds[2]), d = load32(&seeds[3]);
    store32(&state->s1,a < 2 ? a + 2 : a);
    store32(&state->s2,b < 8 ? b + 8 : b);
    store32(&state->s3,c < 16 ? c + 16 : c);
    store32(&state->s4,d < 128 ? d + 128 : d);
    __u32 discard;
    for (int i = 0; i < 10; ++i)
        k3_prandom_u32_state(state,&discard);
}

void k3_next_pseudo_random32(const __u32 *seed,__u32 *out)
{
    int value = load32(seed), lo = value % 65536, hi = value / 65536;
    int cross = (hi * 26125 + lo * 25) % 65536;
    int next = (lo * 26125 + cross * 65536 + 1013904223) % 4294967296;
    store32(out,next);
}
void k3_prandom_octets_state(struct rnd_state *state,unsigned char *out,unsigned long count)
{
    unsigned long i = 0;
    while (i < count) {
        __u32 value;
        k3_prandom_u32_state(state,&value);
        int byte = 0;
        while (byte < 4 && i < count) { out[i] = value.octets[byte]; i++; byte++; }
    }
}
