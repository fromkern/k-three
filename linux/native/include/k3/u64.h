/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_U64_H
#define K3_NATIVE_U64_H
#include <k3/page.h>
/* Explicit binary protocol values, not native unsigned C type aliases.
 * Two native cells store [low32, high32], each 0..4294967295. Arithmetic wraps
 * modulo 2^64. Out-of-range shifts yield zero. divmod by zero yields q=0,r=a.
 * Checked output spans must be mapped/writable; mapping faults can still trap.
 */
k3_word k3t_u64_add(k3_word al, k3_word ah, k3_word bl, k3_word bh, k3_word *out);
k3_word k3t_u64_sub(k3_word al, k3_word ah, k3_word bl, k3_word bh, k3_word *out);
k3_word k3t_u64_mul(k3_word al, k3_word ah, k3_word bl, k3_word bh, k3_word *out);
k3_word k3t_u64_and(k3_word al, k3_word ah, k3_word bl, k3_word bh, k3_word *out);
k3_word k3t_u64_or(k3_word al, k3_word ah, k3_word bl, k3_word bh, k3_word *out);
k3_word k3t_u64_xor(k3_word al, k3_word ah, k3_word bl, k3_word bh, k3_word *out);
k3_word k3t_u64_not(k3_word low, k3_word high, k3_word *out);
k3_word k3t_u64_shl(k3_word low, k3_word high, k3_word count, k3_word *out);
k3_word k3t_u64_shr(k3_word low, k3_word high, k3_word count, k3_word *out);
k3_word k3t_u64_compare(k3_word al, k3_word ah, k3_word bl, k3_word bh, k3_word *out);
/* Four output cells: quotient low/high, remainder low/high. */
k3_word k3t_u64_divmod(k3_word al, k3_word ah, k3_word bl, k3_word bh, k3_word *out);
/* Eight native cells containing octets 0..255. endian=0 little, 1 big. */
k3_word k3t_u64_load_octets(k3_addr source, k3_word endian, k3_word *out);
k3_word k3t_u64_store_octets(k3_word low, k3_word high, k3_addr destination, k3_word endian);
#endif
