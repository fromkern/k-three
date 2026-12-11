/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_HASH_H
#define K3_NATIVE_HASH_H
/* Multiplication modulo 3^27, followed by high-trit selection. The multiplier
 * is coprime to 3, so the full-word map is a permutation. Not cryptographic. */
#define K3_HASH_TRITS 27
#define GOLDEN_RATIO_PRIME 2912719054739UL
unsigned long k3_hash_word(unsigned long value);
unsigned long hash_long(unsigned long value,unsigned int trits);
unsigned long hash_ptr(const void *pointer,unsigned int trits);
/* Legacy scalar name accepts native C words; binary-field aggregates reject. */
#define __hash_32 k3_hash_word
#define hash_32 hash_long
#endif
