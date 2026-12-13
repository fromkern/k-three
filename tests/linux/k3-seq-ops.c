/* SPDX-License-Identifier: EUPL-1.2 */
#include <asm/k3_seq.h>

int k3_seq_ops(void);

static int different(const char *a, const char *b, int len)
{
    for (int i = 0; i < len; i++)
        if (a[i] != b[i])
            return 1;
    return 0;
}

int k3_seq_ops(void)
{
    struct seq_file seq;
    char buf[40];
    __k3_u54 max = {7625597484986UL, 7625597484986UL};
    __k3_s54 min = {-3812798742493L, -3812798742493L};
    __k3_u54 zero = {0, 0};
    seq.buf = buf;
    seq.size = sizeof(buf);
    seq.count = 0;
    k3_seq_signed(&seq, "::", min);
    if (seq.count != 29 || different(buf, "::-29074868501520029845195084", 29))
        return 1;
    seq.count = 0;
    k3_seq_decimal(&seq, NULL, max, 27, false, false);
    if (seq.count != 27 || different(buf, " 58149737003040059690390168", 27))
        return 2;
    seq.count = 0;
    k3_seq_hex(&seq, ":", max, 24);
    if (seq.count != 25 || different(buf, ":003019af8f355a2101f51298", 25))
        return 3;
    k3_seq_hex(&seq, "", zero, 0);
    if (seq.count != 26 || buf[25] != '0')
        return 4;
    seq.size = 4;
    seq.count = 0;
    buf[4] = '!';
    k3_seq_decimal(&seq, ":", zero, 3, false, false);
    if (!seq_has_overflowed(&seq) || buf[4] != '!')
        return 5;
    seq.count = 0;
    k3_seq_hex(&seq, NULL, zero, 7625597484986UL);
    if (!seq_has_overflowed(&seq) || buf[4] != '!')
        return 6;
    seq.count = 0;
    k3_seq_hex(&seq, "=", zero, 3);
    if (!seq_has_overflowed(&seq) || different(buf, "=000!", 5))
        return 7;
    return 0;
}
