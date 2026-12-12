/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_TIME54_H
#define K3_TIME54_H
#include <asm/k3_math54.h>

typedef __k3_s54 time64_t;
typedef __k3_u54 timeu64_t;
struct timespec64 {
    time64_t tv_sec;
    long tv_nsec;
};
struct itimerspec64 {
    struct timespec64 it_interval;
    struct timespec64 it_value;
};

#define K3_NS_PER_SEC 1000000000L
#define TIME_UPTIME_SEC_MAX (30L * 365 * 24 * 3600)
/* Balanced initializer pairs. floor((3^54-1)/(2*10^9)) in radix 3^27. */
#define K3_TIME_MAX_INIT {3812798742493, 3812798742493}
#define K3_TIME_MIN_INIT {-3812798742493, -3812798742493}
#define K3_KTIME_SEC_MAX_INIT {-1534708735402, 3813}
#define K3_KTIME_SEC_MIN_INIT {1534708735402, -3813}

int timespec64_compare(const struct timespec64 *a, const struct timespec64 *b);
int timespec64_equal(const struct timespec64 *a, const struct timespec64 *b);
_Bool timespec64_is_epoch(const struct timespec64 *ts);
_Bool timespec64_valid(const struct timespec64 *ts);
_Bool timespec64_valid_strict(const struct timespec64 *ts);
_Bool timespec64_valid_settod(const struct timespec64 *ts);

/* Pointer ABI. All inputs consumed before publication. Checked operations
 * preserve the destination on range failure. Callers serialize shared data. */
void k3_ns_to_timespec64(const __k3_s54 *ns, struct timespec64 *out);
void k3_timespec64_to_ns(const struct timespec64 *ts, __k3_s54 *out);
_Bool k3_set_normalized_timespec64(struct timespec64 *out,
                                   const time64_t *sec, const __k3_s54 *ns);
_Bool k3_timespec64_add_ns(struct timespec64 *ts, const timeu64_t *ns);
_Bool k3_timespec64_add(const struct timespec64 *a, const struct timespec64 *b,
                        struct timespec64 *out);
_Bool k3_timespec64_sub(const struct timespec64 *a, const struct timespec64 *b,
                        struct timespec64 *out);
void k3_timespec64_add_safe(const struct timespec64 *a, const struct timespec64 *b,
                            struct timespec64 *out);
#endif
