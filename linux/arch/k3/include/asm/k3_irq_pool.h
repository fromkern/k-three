/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_IRQ_POOL_H
#define K3_IRQ_POOL_H
#include <asm/k3_blake2s.h>
#include <crypto/blake2s.h>
#ifdef CONFIG_SMP
#error K3 interrupt entropy collection requires per-CPU hotplug support on SMP
#endif

/* Linux's two-message-word SipHash interrupt compressor. A native
 * pointer or clock exceeds a HalfSipHash word. Use the full permutation
 * with two bounded numeric limbs per lane, never a truncated pointer. */
struct k3_sip_lane { long lo, hi; };
#define K3_IRQ_POOL_INIT { {0x70736575L, 0x736f6d65L}, {0x6e646f6dL, 0x646f7261L}, \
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

static inline void k3_sip_absorb(struct k3_sip_lane *s, struct k3_sip_lane value)
{
    k3_sip_xor(&s[3], value);
    k3_sip_step(&s[0], &s[1], 8192, true);
    k3_sip_step(&s[2], &s[3], 65536, false);
    k3_sip_step(&s[0], &s[3], 2097152, false);
    k3_sip_step(&s[2], &s[1], 131072, true);
    k3_sip_xor(&s[0], value);
}

static inline long k3_sip_swap(long value)
{
    long reversed = 0;
    for (int i = 0; i < 4; ++i) {
        reversed = reversed * 256 + value % 256;
        value /= 256;
    }
    return reversed;
}

static inline void k3_irq_mix(struct k3_sip_lane *s, unsigned long entropy,
                              unsigned long ip, unsigned long irq)
{
    struct k3_sip_lane value = k3_sip_cell(ip), number = k3_sip_cell(irq);
    k3_sip_xor(&value, (struct k3_sip_lane){k3_sip_swap(number.hi), k3_sip_swap(number.lo)});
    k3_sip_absorb(s, k3_sip_cell(entropy));
    k3_sip_absorb(s, value);
}

static inline unsigned int k3_irq_credit(unsigned int count)
{
    unsigned int bits = (count % 65536) / 64;
    return !bits ? 1 : bits > 128 ? 128 : bits;
}

static inline unsigned int k3_delta_credit(unsigned long delta)
{
    unsigned int bits = 0;
    while (delta >= 2 && bits < 11) {
        delta /= 2;
        bits++;
    }
    return bits;
}

/* Input lengths count native storage cells, including for structures
 * and clocks. Six octets encode every residue. No credit is implied. */
static inline void k3_blake2s_cells(struct blake2s_state *state, const void *buf,
                                    unsigned long len)
{
    const unsigned long *src = buf;
    u8 block[6];
    while (len) {
        unsigned long value = *src++;
        for (int i = 0; i < 6; i++) {
            block[i].octets[0] = value % 256;
            value /= 256;
        }
        blake2s_update(state, block, 6);
        len--;
    }
    memzero_explicit(block, sizeof(block));
}

/* input_event carries u16 type/code and s32 value. The input layer
 * passes negative values through an unsigned native parameter. */
static inline bool k3_input_event_tag(unsigned int type, unsigned int code,
                                      unsigned int value, unsigned int *tag, unsigned char *last)
{
    long signed_value = (long)value;
    if (type > 65535 || code > 65535 || signed_value < -2147483648L ||
        signed_value > 4294967295L)
        return false;
    long raw = signed_value < 0 ? signed_value + K3_B2_MOD : signed_value;
    *tag = k3_b2_xor(k3_b2_xor(type * 16, code), k3_b2_xor(code / 16, raw));
    *last = raw % 256;
    return true;
}

/* Published GRND_NONBLOCK, GRND_RANDOM and GRND_INSECURE values are
 * 1, 2 and 4. RANDOM and INSECURE are mutually exclusive. */
static inline bool k3_getrandom_options(unsigned int flags, bool *nonblock, bool *insecure)
{
    if (flags > 7 || (flags >= 4 && (flags / 2) % 2))
        return false;
    *nonblock = flags % 2;
    *insecure = flags >= 4;
    return true;
}

static inline void k3_extract_cells(u8 *out, unsigned long size, const u8 *seed,
                                   const void *cells, unsigned long count)
{
    struct blake2s_state state;
    blake2s_init_key(&state, size, seed, BLAKE2S_HASH_SIZE);
    k3_blake2s_cells(&state, cells, count);
    blake2s_final(&state, out);
}
#endif
