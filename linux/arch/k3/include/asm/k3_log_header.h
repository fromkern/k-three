/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_LOG_HEADER_H
#define K3_LOG_HEADER_H
#include <asm/k3_scale.h>
#include <asm/k3_div54.h>
#include <asm/k3_math54.h>

/* Signed monotonic deltas truncate toward zero. Divide the magnitude
 * before formatting so negative sub-microsecond intervals print as 0. */
static inline void k3_log_elapsed_us(char *buf, const __k3_s54 *end,
                                     const __k3_s54 *start)
{
    __k3_s54 delta;
    __k3_u54 magnitude;
    if (!k3_s54_combine(end, start, 1, 0, &delta))
        __builtin_trap();
    int negative = k3_s54_magnitude(&delta, &magnitude);
    k3_u54_div_word(&magnitude, 1000);
    if (negative && (magnitude.low || magnitude.high))
        *buf++ = '-';
    int n = k3_num_to_str54(buf, 26, &magnitude, 0);
    buf[n] = 0;
}

/* Linux printk time is a seconds field of at least five columns
 * followed by six truncated decimal microsecond digits. The full
 * T54 nanosecond range needs up to 17 seconds digits. */
static inline unsigned int k3_log_time(__k3_u54 ns, char *buf)
{
    unsigned long usec = k3_u54_div_word(&ns, 1000000000UL) / 1000UL;
    buf[0] = '[';
    unsigned int n = 1 + k3_num_to_str54(buf + 1, 17, &ns, 5);
    buf[n++] = '.';
    for (int i = 5; i >= 0; --i) {
        buf[n + i] = '0' + usec % 10;
        usec /= 10;
    }
    n += 6;
    buf[n++] = ']';
    buf[n] = 0;
    return n;
}

/* The /dev/kmsg header uses decimal SYSLOG priority, sequence number
 * and microseconds. The logging core retains full natural T54 values.
 * Two 26-digit values, up to 14 priority digits and a caller suffix
 * fit well within this local buffer. Never write beyond size - 1. */
static inline unsigned int k3_log_header(char *buf, unsigned long size,
        unsigned int facility, unsigned int level, __k3_u54 seq,
        __k3_u54 ns, _Bool cont, const char *caller)
{
    char tmp[96];
    __k3_u54 priority = {facility * 8U + level, 0};
    unsigned int n = k3_num_to_str54(tmp, 26, &priority, 0);
    tmp[n++] = ',';
    n += k3_num_to_str54(tmp + n, 26, &seq, 0);
    tmp[n++] = ',';
    k3_u54_div_word(&ns, 1000);
    n += k3_num_to_str54(tmp + n, 26, &ns, 0);
    tmp[n++] = ',';
    tmp[n++] = cont ? 'c' : '-';
    while (*caller) {
        if (n >= sizeof(tmp) - 1)
            __builtin_trap();
        tmp[n++] = *caller++;
    }
    tmp[n++] = ';';
    if (!size)
        return 0;
    if (n >= size)
        n = size - 1;
    for (unsigned int i = 0; i < n; i++)
        buf[i] = tmp[i];
    buf[n] = 0;
    return n;
}
#endif
