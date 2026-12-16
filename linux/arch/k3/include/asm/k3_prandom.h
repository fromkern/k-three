/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_PRANDOM_H
#define K3_NATIVE_PRANDOM_H
#include <asm/types.h>
/* Explicit fixed-binary LFSR/LCG algorithm state, not native integer aliases.
 * These deterministic generators neither produce nor credit kernel entropy. */
struct rnd_state { __u32 s1,s2,s3,s4; };
void k3_prandom_seed_state(struct rnd_state *state,const __u64 *seed);
void k3_prandom_u32_state(struct rnd_state *state,__u32 *out);
void k3_next_pseudo_random32(const __u32 *seed,__u32 *out);
void k3_prandom_octets_state(struct rnd_state *state,unsigned char *out,unsigned long count);
void k3_prandom_initialize_full(struct rnd_state *state,const __u32 *seeds);
void prandom_seed_full_state(struct rnd_state *state);
#define K3_PRANDOM_VALUE_UNSUPPORTED(...) ({ _Static_assert(0,"use explicit k3_prandom_* pointer/record interfaces; once and native byte adapters require a port"); 0; })
#define prandom_seed_state(...) K3_PRANDOM_VALUE_UNSUPPORTED(__VA_ARGS__)
#define prandom_u32_state(...) K3_PRANDOM_VALUE_UNSUPPORTED(__VA_ARGS__)
#define next_pseudo_random32(...) K3_PRANDOM_VALUE_UNSUPPORTED(__VA_ARGS__)
#define prandom_bytes_state(...) K3_PRANDOM_VALUE_UNSUPPORTED(__VA_ARGS__)
#define prandom_init_once(...) K3_PRANDOM_VALUE_UNSUPPORTED(__VA_ARGS__)
#endif
