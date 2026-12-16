/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/cache.h>
#include <asm/k3_log_header.h>

static int ready __ro_after_init;
static char label[] __ro_after_init = "kmsg";

int k3_printk_ops(void);
int k3_printk_ops(void)
{
    __k3_u54 seq = { 9, 1 };
    __k3_u54 stamp = { 1999, 0 };
    char out[96];
    __k3_s54 a = { 999, 0 }, b = { 0, 0 };
    k3_log_elapsed_us(out, &b, &a);
    if (out[0] != '0' || out[1]) return -21;
    a.high = 1;
    const char *elapsed = "-7625597485";
    k3_log_elapsed_us(out, &b, &a);
    for (int i = 0; i < 12; ++i)
        if (out[i] != elapsed[i]) return -22;
    k3_log_elapsed_us(out, &a, &b);
    for (int i = 0; i < 11; ++i)
        if (out[i] != elapsed[i + 1]) return -23;
    const char *expected = "29,7625597484996,1,c,caller=C2;";
    const char *short_time = "[    0.000001]";
    if (k3_log_time(stamp, out) != 14)
        return 11;
    for (int i = 0; i <= 14; ++i)
        if (out[i] != short_time[i])
            return 12;
    __k3_u54 max = { 7625597484986UL, 7625597484986UL };
    const char *full_time = "[58149737003040059.690390]";
    if (k3_log_time(max, out) != 26)
        return 13;
    for (int i = 0; i <= 26; ++i)
        if (out[i] != full_time[i])
            return 14;
    if (ready || label[0] != 'k')
        return 1;
    ready = 1;
    unsigned int n = k3_log_header(out, sizeof(out), 3, 5, seq, stamp, ready, ",caller=C2");
    if (n != 31 || out[n])
        return 2;
    for (unsigned int i = 0; i < n; i++)
        if (out[i] != expected[i])
            return 3;
    out[4] = 99;
    if (k3_log_header(out, 4, 3, 5, seq, stamp, 0, "") != 3 ||
        out[2] != ',' || out[3] || out[4] != 99)
        return 4;
    if (k3_log_header(out, 0, 3, 5, seq, stamp, 0, "") || out[0] != '2')
        return 5;
    return 0;
}
