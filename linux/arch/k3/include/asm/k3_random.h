/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_RANDOM_H
#define K3_NATIVE_RANDOM_H
#include <asm/types.h>
/* Pure conversion/rejection helpers: canonical octets (word: six, tryte: two,
 * binary32 value: four) or a sample in the explicitly named numeric domain.
 * 1 accepted; 0 rejected candidate; -1 malformed. Outputs change only on 1.
 * No entropy is produced or credited by these arithmetic functions. */
int k3_random_word_candidate(const unsigned char *octets,unsigned long *out);
int k3_random_below_candidate(unsigned long sample,unsigned long ceil,unsigned long *out);
int k3_random_tryte_candidate(const unsigned char *octets,unsigned char *out);
int k3_random_binary32_candidate(const unsigned char *octets,unsigned long *out);
int k3_random_binary32_below_candidate(unsigned long sample,unsigned long ceil,unsigned long *out);
/* Real Linux RNG provider adapter. k3_get_random_octets/wait_for_random_bytes
 * must resolve to upstream; the reference MMIO PRNG is not an entropy source.
 * Native words are uniform in [0,3^27). Binary records use explicit pointers.
 * The binary crypto core supplies canonical octets through the named boundary;
 * public get_random_bytes fills complete native storage words (sizeof units),
 * while k3_get_random_trytes emits canonical 9-trit character values. */
void k3_get_random_octets(void *out,unsigned long len);
void k3_get_random_trytes(unsigned char *out,unsigned long len);
unsigned long get_random_long(void);
unsigned long k3_get_random_below(unsigned long ceil);
unsigned long k3_get_random_above(unsigned long floor);
unsigned long k3_get_random_inclusive(unsigned long floor,unsigned long ceil);
void k3_get_random_u8(__u8 *out);
void k3_get_random_u16(__u16 *out);
void k3_get_random_u32(__u32 *out);
void k3_get_random_u64(__u64 *out);
int get_random_long_wait(unsigned long *out);
int k3_get_random_u32_wait(__u32 *out);
int k3_get_random_u64_wait(__u64 *out);
/* Numeric decoding is an explicit binary32 boundary, not a u32 C type alias. */
unsigned long k3_get_random_binary32_value(void);
unsigned long k3_get_random_binary32_below(unsigned long ceil);
unsigned long k3_get_random_binary32_above(unsigned long floor);
unsigned long k3_get_random_binary32_inclusive(unsigned long floor,unsigned long ceil);
#define K3_RANDOM_VALUE_ABI_UNSUPPORTED(...) ({ _Static_assert(0,"binary RNG aggregates require explicit k3_get_random_u* pointer codecs or native k3_get_random_below"); 0; })
#define get_random_u8(...) K3_RANDOM_VALUE_ABI_UNSUPPORTED(__VA_ARGS__)
#define get_random_u16(...) K3_RANDOM_VALUE_ABI_UNSUPPORTED(__VA_ARGS__)
#define get_random_u32(...) K3_RANDOM_VALUE_ABI_UNSUPPORTED(__VA_ARGS__)
#define get_random_u64(...) K3_RANDOM_VALUE_ABI_UNSUPPORTED(__VA_ARGS__)
#define get_random_u32_below(...) K3_RANDOM_VALUE_ABI_UNSUPPORTED(__VA_ARGS__)
#define get_random_u32_above(...) K3_RANDOM_VALUE_ABI_UNSUPPORTED(__VA_ARGS__)
#define get_random_u32_inclusive(...) K3_RANDOM_VALUE_ABI_UNSUPPORTED(__VA_ARGS__)
#endif
