/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/posix-timers_types.h>

int k3_clock_ops(void);
int k3_clock_ops(void)
{
    for (int k = 0; k < CPUCLOCK_MAX; ++k) {
        clockid_t p = make_process_cpuclock(12345, k);
        clockid_t t = make_thread_cpuclock(12345, k);
        if (p != -98768 + k || t != p + 4) return 1;
        if (CPUCLOCK_PID(p) != 12345 || CPUCLOCK_PID(t) != 12345) return 2;
        if (CPUCLOCK_PERTHREAD(p) || !CPUCLOCK_PERTHREAD(t)) return 3;
        if (CPUCLOCK_WHICH(p) != k || CPUCLOCK_WHICH(t) != k) return 4;
    }
    if (fd_to_clockid(0) != -5 || clockid_to_fd(fd_to_clockid(384)) != 384) return 5;
    if (fd_to_clockid(-1) != -1 || make_process_cpuclock(UINT_MAX, 0) != -1) return 6;
    if (CPUCLOCK_PID(INT_MIN) != (INT_MAX-1)/8 || k3_clock_selector(INT_MIN) != 3) return 7;
    if (fd_to_clockid((INT_MAX-1)/8) != INT_MIN) return 8;
    return make_process_cpuclock((INT_MAX-1)/8, 0) != -1;
}
