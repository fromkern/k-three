/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_SCHED_DEBUG_H
#define K3_SCHED_DEBUG_H
#include <asm/k3_scale.h>
#include <asm/k3_hrtimer.h>
#include <asm/k3_pelt.h>

/* Linux's split-ns columns use signed milliseconds and six remainder
 * digits. In particular -1 ns prints as 0.000001, not -0.000001. */
static inline char *k3_sched_number(char *buf, __k3_u54 bits, bool split)
{
    __k3_s54 value = k3_hrtimer_from_ns(bits);
    __k3_u54 mag;
    int negative = k3_s54_magnitude(&value, &mag);
    unsigned long rem = 0;
    char *p = buf;
    if (split)
        rem = k3_u54_div_word(&mag, 1000000);
    if (negative && (mag.low || mag.high))
        *p++ = '-';
    int digits = k3_num_to_str54(p, 26, &mag, 0);
    if (!digits)
        __builtin_trap();
    p += digits;
    if (split) {
        *p++ = '.';
        for (int i = 5; i >= 0; i--) {
            p[i] = '0' + rem % 10;
            rem /= 10;
        }
        p += 6;
    }
    *p = 0;
    return buf;
}
#endif
