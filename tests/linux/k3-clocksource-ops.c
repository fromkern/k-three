/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/string.h>
#include <linux/tick.h>
#include <linux/sched.h>
#include <asm/k3_sched_avg.h>

int k3_clocksource_ops(void);
int k3_clocksource_ops(void)
{
    if (UTIL_AVG_UNCHANGED != 2541865828329UL ||
        k3_util_est_value(0) || k3_util_est_value(UTIL_AVG_UNCHANGED) ||
        k3_util_est_value(1024) != 1024 ||
        k3_util_est_value(UTIL_AVG_UNCHANGED + 1024) != 1024)
        return 35;
    __k3_u54 avg = { 7625597484986UL, 2 };
    k3_update_avg(&avg, (__k3_u54){ 15, 3 });
    if (avg.high != 3 || avg.low != 1)
        return 32;
    k3_update_avg(&avg, (__k3_u54){ 7625597484971UL, 2 });
    if (avg.high != 2 || avg.low != 7625597484986UL)
        return 33;
    if (k3_weight_from_cgroup(100) != 1024 || k3_weight_to_cgroup(1024) != 100 ||
        k3_weight_to_cgroup(0) != 1 || k3_weight_to_cgroup(7625597484986UL) != 10000)
        return 34;
    __k3_u54 unlimited = k3_rt_runtime_ns(-1);
    __k3_u54 usual = k3_rt_runtime_ns(950000);
    __k3_u54 large = k3_rt_runtime_ns(3812798742493L);
    if (unlimited.high != 7625597484986UL || unlimited.low != unlimited.high ||
        usual.high || usual.low != 950000000UL ||
        large.high != 499 || large.low != 7625597484487UL)
        return 31;
    unsigned long m = 17;
    if ((CLOCK_SOURCE_MUST_VERIFY & CLOCK_SOURCE_IS_CONTINUOUS) ||
        (CLOCK_EVT_FEAT_KTIME & CLOCK_EVT_FEAT_ONESHOT) ||
        CLOCK_SOURCE_VERIFY_PERCPU != 19683 || CLOCK_EVT_FEAT_HRTIMER != 2187)
        return 9;
    if (k3_clock_ratio(1, 0, 0, false, &m) ||
        k3_clock_ratio(1, 1, 54, false, &m) ||
        k3_clock_ratio(1, 1, 27, false, &m) ||
        k3_clock_ratio(4, 1, 53, true, &m) || m != 17)
        return 1;
    if (clocksource_freq2mult(1000, 3, 500) != 14 || div_sc(500, 1000, 3) != 13)
        return 2;
    if (clocksource_hz2mult(12345678, 11) != 14348908 ||
        clocksource_khz2mult(12345, 14) != 387441798)
        return 3;
    if (clocksource_freq2mult(7625597484986U, 53, 1) != 2541865828329U ||
        div_sc(7625597484985UL, 7625597484986UL, 27) != 7625597484985UL)
        return 4;
    __k3_u54 cycles = { 7625597484986U, 2541865828329U };
    __k3_s54 ns = clocksource_cyc2ns(cycles, 81, 5);
    if (ns.low != 2541865828328L || ns.high != 847288609443L)
        return 5;
    cycles.low = 8;
    cycles.high = 0;
    ns = clocksource_cyc2ns(cycles, 1, 1);
    if (ns.low != 2 || ns.high)
        return 6;
#ifndef CONFIG_NO_HZ_COMMON
    ktime_t wake;
    ns = tick_nohz_get_sleep_length(&wake);
    if (ns.low != TICK_NSEC || ns.high || wake.low != TICK_NSEC || wake.high)
        return 7;
    cycles = get_cpu_idle_time_us(0, NULL);
    if (cycles.low != 7625597484986U || cycles.high != 7625597484986U)
        return 8;
#endif
    return 0;
}
