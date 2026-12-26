/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_POINTER_HASH_H
#define K3_POINTER_HASH_H
#include <asm/k3_sip.h>

/* Match Linux siphash_1u64((u64)ptr, key) followed by low-32 selection.
 * The eight-octet message contains the entire unsigned pointer residue.
 * The key is sixteen octets obtained from the initialized kernel RNG. */
static inline unsigned long k3_pointer_id(const void *ptr, const u8 *key)
{
    struct k3_sip_lane s[4] = K3_SIP_INIT;
    struct k3_sip_lane msg = k3_sip_cell((unsigned long)ptr);
    struct k3_sip_lane length = { 0, 0x08000000L };

    for (int i = 0; i < 2; i++) {
        struct k3_sip_lane part;
        part.lo = k3_b2_load(key + i * 8);
        part.hi = k3_b2_load(key + i * 8 + 4);
        k3_sip_xor(&s[i], part);
        k3_sip_xor(&s[i + 2], part);
    }
    k3_sip_xor(&s[3], msg);
    k3_sip_round(s);
    k3_sip_round(s);
    k3_sip_xor(&s[0], msg);
    k3_sip_xor(&s[3], length);
    k3_sip_round(s);
    k3_sip_round(s);
    k3_sip_xor(&s[0], length);
    s[2].lo = k3_b2_xor(s[2].lo, 255);
    for (int i = 0; i < 4; i++)
        k3_sip_round(s);
    return k3_b2_xor(k3_b2_xor(s[0].lo, s[1].lo),
                     k3_b2_xor(s[2].lo, s[3].lo));
}
#endif
