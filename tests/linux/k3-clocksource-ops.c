/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/string.h>
#include <linux/tick.h>

int k3_clocksource_ops(void);
int k3_clocksource_ops(void)
{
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
