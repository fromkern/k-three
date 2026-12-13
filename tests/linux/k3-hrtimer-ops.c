/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/sched.h>
#include <linux/hrtimer.h>

int k3_hrtimer_ops(void);
int k3_hrtimer_ops(void)
{
    struct hrtimer timer;
    ktime_t zero = { 0, 0 };
    ktime_t one = { 1, 0 };
    ktime_t neg = { -1, 0 };
    ktime_t max = K3_TIME_MAX_INIT;
    ktime_t min = K3_TIME_MIN_INIT;
    ktime_t tick = { 3812798742493, 0 };
    hrtimer_delta_t step = { 1, 0 };
    hrtimer_delta_t wide = { 3812798742494UL, 0 };
    ktime_t result;

    if (HRTIMER_MODE_REL_PINNED_SOFT != 13 || HRTIMER_MODE_REL_PINNED_HARD != 31)
        return 1;
    hrtimer_set_expires_range(&timer, tick, one);
    result = hrtimer_get_expires(&timer);
    if (result.low != -3812798742493 || result.high != 1) return 2;
    result = hrtimer_get_softexpires_tv64(&timer);
    if (k3_ktime_compare(&result, &tick)) return 3;
    hrtimer_set_expires_range_ns(&timer, zero, wide);
    result = hrtimer_get_expires_ns(&timer);
    if (result.low != -3812798742493 || result.high != 1) return 4;
    if (k3_ktime_compare(&timer._softexpires, &zero)) return 5;
    hrtimer_add_expires(&timer, one);
    if (timer.node.expires.low != -3812798742492 || timer._softexpires.low != 1)
        return 6;

    hrtimer_set_expires_tv64(&timer, neg);
    timer.is_rel = false;
    result = __hrtimer_expires_remaining_adjusted(&timer, one);
    if (result.low != -2 || result.high) return 7;
    timer.is_rel = true;
    result = __hrtimer_expires_remaining_adjusted(&timer, one);
    if (result.low != -2 - (IS_ENABLED(CONFIG_TIME_LOW_RES) ? (int)hrtimer_resolution : 0))
        return 8;
    timer.is_rel = false;
    hrtimer_set_expires_range_ns(&timer, max, step);
    if (k3_ktime_compare(&timer.node.expires, &max)) return 9;
    hrtimer_add_expires_ns(&timer, step);
    if (k3_ktime_compare(&timer.node.expires, &min) ||
        k3_ktime_compare(&timer._softexpires, &min)) return 10;
    result = __hrtimer_expires_remaining_adjusted(&timer, one);
    if (k3_ktime_compare(&result, &max)) return 11;
    hrtimer_set_expires(&timer, max);
    result = __hrtimer_expires_remaining_adjusted(&timer, neg);
    if (k3_ktime_compare(&result, &min)) return 12;
    hrtimer_add_expires(&timer, one);
    if (k3_ktime_compare(&timer.node.expires, &max)) return 13;
    timer.state = HRTIMER_STATE_ENQUEUED;
    if (!hrtimer_is_queued(&timer)) return 14;
    timer.state = HRTIMER_STATE_INACTIVE;
    return hrtimer_is_queued(&timer);
}
