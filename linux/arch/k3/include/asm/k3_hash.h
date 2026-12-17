/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_HASH_H
#define K3_NATIVE_HASH_H
/* Multiplication modulo 3^27, followed by high-trit selection. The multiplier
 * is coprime to 3, so the full-word map is a permutation. Not cryptographic. */
#define K3_HASH_TRITS 27
/* HASH_SIZE is an array bound. Preserve its integer constant expression
 * while counting index trits, including a one-bucket table (order 0). */
#define K3_HASH_ORDER(n) (\
    (n) >= (1UL << 26) ? 26 : (n) >= (1UL << 25) ? 25 : \
    (n) >= (1UL << 24) ? 24 : (n) >= (1UL << 23) ? 23 : \
    (n) >= (1UL << 22) ? 22 : (n) >= (1UL << 21) ? 21 : \
    (n) >= (1UL << 20) ? 20 : (n) >= (1UL << 19) ? 19 : \
    (n) >= (1UL << 18) ? 18 : (n) >= (1UL << 17) ? 17 : \
    (n) >= (1UL << 16) ? 16 : (n) >= (1UL << 15) ? 15 : \
    (n) >= (1UL << 14) ? 14 : (n) >= (1UL << 13) ? 13 : \
    (n) >= (1UL << 12) ? 12 : (n) >= (1UL << 11) ? 11 : \
    (n) >= (1UL << 10) ? 10 : (n) >= (1UL << 9) ? 9 : \
    (n) >= (1UL << 8) ? 8 : (n) >= (1UL << 7) ? 7 : \
    (n) >= (1UL << 6) ? 6 : (n) >= (1UL << 5) ? 5 : \
    (n) >= (1UL << 4) ? 4 : (n) >= (1UL << 3) ? 3 : \
    (n) >= (1UL << 2) ? 2 : (n) >= (1UL << 1) ? 1 : \
    0)

#define GOLDEN_RATIO_PRIME 2912719054739UL
unsigned long k3_hash_word(unsigned long value);
unsigned long hash_long(unsigned long value,unsigned int trits);
unsigned long hash_ptr(const void *pointer,unsigned int trits);
/* Legacy scalar name accepts native C words; binary-field aggregates reject. */
#define __hash_32 k3_hash_word
#define hash_32 hash_long
#endif
