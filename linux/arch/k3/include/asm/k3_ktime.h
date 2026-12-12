/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_KTIME_H
#define K3_KTIME_H
#include <asm/k3_time54.h>

/* ktime_t from linux/types.h is already __k3_s54, in nanoseconds.
 * These pointer operations also work in freestanding architecture units.
 * No scalar coercion of an aggregate or an external-format s64 is valid. */
#define k3_ktime_compare k3_s54_compare
#define k3_ktime_before(a,b) (k3_s54_compare((a),(b)) < 0)
#define k3_ktime_after(a,b) (k3_s54_compare((a),(b)) > 0)
#define k3_ktime_add(a,b,out) k3_s54_combine((a),(b),0,0,(out))
#define k3_ktime_sub(a,b,out) k3_s54_combine((a),(b),1,0,(out))
#define k3_ktime_to_timespec64 k3_ns_to_timespec64
_Bool k3_ktime_to_timespec64_cond(const __k3_s54 *kt, struct timespec64 *out);
void k3_ktime_divns(const __k3_s54 *kt, const __k3_s54 *divisor, __k3_s54 *out);
void k3_ktime_to_us(const __k3_s54 *kt, __k3_s54 *out);
void k3_ktime_to_ms(const __k3_s54 *kt, __k3_s54 *out);
void k3_ktime_add_safe(const __k3_s54 *a, const __k3_s54 *b, __k3_s54 *out);
#endif
