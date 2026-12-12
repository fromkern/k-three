/* SPDX-License-Identifier: EUPL-1.2 */
#include <asm/k3_time54.h>

int timespec64_compare(const struct timespec64 *a, const struct timespec64 *b)
{
    int order = k3_s54_compare(&a->tv_sec, &b->tv_sec);
    if (order) return order;
    return a->tv_nsec - b->tv_nsec;
}

int timespec64_equal(const struct timespec64 *a, const struct timespec64 *b)
{
    return !k3_s54_compare(&a->tv_sec, &b->tv_sec) && a->tv_nsec == b->tv_nsec;
}

_Bool timespec64_is_epoch(const struct timespec64 *ts)
{
    return !ts->tv_sec.low && !ts->tv_sec.high && !ts->tv_nsec;
}

_Bool timespec64_valid(const struct timespec64 *ts)
{
    time64_t zero = {0, 0};
    return k3_s54_compare(&ts->tv_sec, &zero) >= 0 &&
           ts->tv_nsec >= 0 && ts->tv_nsec < K3_NS_PER_SEC;
}

_Bool timespec64_valid_strict(const struct timespec64 *ts)
{
    time64_t limit = K3_KTIME_SEC_MAX_INIT;
    return timespec64_valid(ts) && k3_s54_compare(&ts->tv_sec, &limit) < 0;
}

_Bool timespec64_valid_settod(const struct timespec64 *ts)
{
    time64_t limit = K3_KTIME_SEC_MAX_INIT;
    limit.low -= TIME_UPTIME_SEC_MAX;
    return timespec64_valid(ts) && k3_s54_compare(&ts->tv_sec, &limit) < 0;
}

/* Truncating signed division needs a floor correction before publication. */
void k3_ns_to_timespec64(const __k3_s54 *ns, struct timespec64 *out)
{
    __k3_s54 scale = {K3_NS_PER_SEC, 0};
    __k3_s54 zero = {0, 0};
    __k3_s54 q, r;
    k3_s54_divmod(ns, &scale, &q, &r);
    if (r.low < 0) {
        if (!k3_s54_combine(&q, &zero, 0, -1, &q)) __builtin_trap();
        r.low += K3_NS_PER_SEC;
    }
    out->tv_sec.low = q.low;
    out->tv_sec.high = q.high;
    out->tv_nsec = r.low;
}

_Bool k3_set_normalized_timespec64(struct timespec64 *out,
                                   const time64_t *sec, const __k3_s54 *ns)
{
    struct timespec64 delta;
    k3_ns_to_timespec64(ns, &delta);
    if (!k3_s54_combine(sec, &delta.tv_sec, 0, 0, &out->tv_sec)) return 0;
    out->tv_nsec = delta.tv_nsec;
    return 1;
}

static void require_normal(const struct timespec64 *ts)
{
    if (ts->tv_nsec < 0 || ts->tv_nsec >= K3_NS_PER_SEC) __builtin_trap();
}

void k3_timespec64_to_ns(const struct timespec64 *ts, __k3_s54 *out)
{
    time64_t upper = K3_KTIME_SEC_MAX_INIT;
    time64_t lower = K3_KTIME_SEC_MIN_INIT;
    __k3_u54 scale = {K3_NS_PER_SEC, 0};
    __k3_u54 zero = {0, 0};
    __k3_u54 mag, product;
    __k3_s54 base, tail;
    require_normal(ts);
    /* Linux saturates at the whole-second thresholds, even at equality. */
    if (k3_s54_compare(&ts->tv_sec, &upper) >= 0) {
        out->low = 3812798742493;
        out->high = 3812798742493;
        return;
    }
    if (k3_s54_compare(&ts->tv_sec, &lower) <= 0) {
        out->low = -3812798742493;
        out->high = -3812798742493;
        return;
    }
    int negative = k3_s54_magnitude(&ts->tv_sec, &mag);
    if (!k3_u54_muladd_shr(&mag, &scale, &zero, 0, &product)) __builtin_trap();
    k3_s54_from_magnitude(&product, negative, &base);
    tail.low = ts->tv_nsec;
    tail.high = 0;
    if (!k3_s54_combine(&base, &tail, 0, 0, out)) __builtin_trap();
}

static _Bool combine_time(const struct timespec64 *a, const struct timespec64 *b,
                          _Bool subtract, struct timespec64 *out)
{
    require_normal(a);
    require_normal(b);
    long ns = a->tv_nsec;
    if (subtract) ns -= b->tv_nsec;
    else ns += b->tv_nsec;
    int carry = 0;
    if (ns < 0) { ns += K3_NS_PER_SEC; carry = -1; }
    if (ns >= K3_NS_PER_SEC) { ns -= K3_NS_PER_SEC; carry = 1; }
    if (!k3_s54_combine(&a->tv_sec, &b->tv_sec, subtract, carry, &out->tv_sec)) return 0;
    out->tv_nsec = ns;
    return 1;
}

_Bool k3_timespec64_add(const struct timespec64 *a, const struct timespec64 *b,
                        struct timespec64 *out)
{
    return combine_time(a, b, 0, out);
}

_Bool k3_timespec64_sub(const struct timespec64 *a, const struct timespec64 *b,
                        struct timespec64 *out)
{
    return combine_time(a, b, 1, out);
}

void k3_timespec64_add_safe(const struct timespec64 *a, const struct timespec64 *b,
                            struct timespec64 *out)
{
    if (!timespec64_valid(a) || !timespec64_valid(b)) __builtin_trap();
    if (!k3_timespec64_add(a, b, out)) {
        out->tv_sec.low = 3812798742493;
        out->tv_sec.high = 3812798742493;
        out->tv_nsec = 0;
    }
}

_Bool k3_timespec64_add_ns(struct timespec64 *ts, const timeu64_t *ns)
{
    /* Divide first so even the largest natural interval plus tv_nsec fits. */
    timeu64_t q;
    struct timespec64 delta;
    q.low = ns->low;
    q.high = ns->high;
    delta.tv_nsec = k3_u54_div_word(&q, K3_NS_PER_SEC);
    k3_s54_from_magnitude(&q, 0, &delta.tv_sec);
    return k3_timespec64_add(ts, &delta, ts);
}
