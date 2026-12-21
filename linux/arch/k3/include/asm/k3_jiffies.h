/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_NATIVE_JIFFIES_H
#define K3_NATIVE_JIFFIES_H
#include <asm/k3_cputime.h>

#if HZ != 100 || USER_HZ != HZ || TICK_NSEC != 10000000
#error K3 tick conversions require the reference 100 Hz configuration
#endif

/* Round timeout requests upward without overflowing the natural limb.
 * All finite one-word requests fit after division by 10 or 10000. */
#define MAX_SEC_IN_JIFFIES (MAX_JIFFY_OFFSET / HZ)
#define secs_to_jiffies(seconds) ((unsigned long)(seconds) * HZ)
static inline unsigned long __msecs_to_jiffies(unsigned int m)
{
    if ((int)m < 0) return MAX_JIFFY_OFFSET;
    return m / 10U + (m % 10U != 0);
}
static inline unsigned long __usecs_to_jiffies(unsigned int u)
{
    return u / 10000U + (u % 10000U != 0);
}
#define msecs_to_jiffies(m) __msecs_to_jiffies(m)
#define usecs_to_jiffies(u) __usecs_to_jiffies(u)
static inline unsigned int jiffies_to_msecs(unsigned long ticks)
{
    return ticks * 10UL;
}
static inline unsigned int jiffies_to_usecs(unsigned long ticks)
{
    return ticks * 10000UL;
}
static inline __k3_u54 jiffies64_to_nsecs(__k3_u54 ticks)
{
    __k3_u54 scale = { TICK_NSEC, 0 };
    k3_u54_mul_wrap(&ticks, &scale, &ticks);
    return ticks;
}
static inline __k3_u54 jiffies_to_nsecs(unsigned long ticks)
{
    __k3_u54 wide = { ticks, 0 };
    return jiffies64_to_nsecs(wide);
}
static inline __k3_u54 jiffies64_to_msecs(__k3_u54 ticks)
{
    __k3_u54 scale = { 10, 0 };
    k3_u54_mul_wrap(&ticks, &scale, &ticks);
    return ticks;
}
static inline __k3_u54 nsecs_to_jiffies64(__k3_u54 ns)
{
    k3_u54_div_word(&ns, TICK_NSEC);
    return ns;
}
static inline unsigned long nsecs_to_jiffies(__k3_u54 ns)
{
    return nsecs_to_jiffies64(ns).low;
}
static inline unsigned long timespec64_to_jiffies(const struct timespec64 *ts)
{
    if (!timespec64_valid(ts) || ts->tv_sec.high ||
        ts->tv_sec.low > MAX_SEC_IN_JIFFIES)
        return MAX_JIFFY_OFFSET;
    unsigned long ticks = ts->tv_sec.low * HZ;
    ticks += (ts->tv_nsec + TICK_NSEC - 1) / TICK_NSEC;
    return ticks > MAX_JIFFY_OFFSET ? MAX_JIFFY_OFFSET : ticks;
}
static inline void jiffies_to_timespec64(unsigned long ticks, struct timespec64 *ts)
{
    ts->tv_sec.low = ticks / HZ;
    ts->tv_sec.high = 0;
    ts->tv_nsec = ticks % HZ * TICK_NSEC;
}

/* The architecture fixes USER_HZ equal to HZ. */
static inline clock_t jiffies_to_clock_t(unsigned long ticks) { return (clock_t)ticks; }
static inline unsigned long clock_t_to_jiffies(unsigned long ticks) { return ticks; }
static inline __k3_u54 jiffies_64_to_clock_t(__k3_u54 ticks) { return ticks; }
static inline __k3_u54 nsec_to_clock_t(__k3_u54 ns) { return nsecs_to_jiffies64(ns); }
static inline clock_t jiffies_delta_to_clock_t(long delta)
{
    return delta > 0 ? delta : 0;
}
static inline unsigned int jiffies_delta_to_msecs(long delta)
{
    return delta > 0 ? jiffies_to_msecs(delta) : 0;
}
#endif
