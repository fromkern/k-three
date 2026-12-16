/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/ctype.h>
#include <linux/percpu.h>

static DEFINE_PER_CPU(unsigned long, k3_counter);
int k3_cell_ops(void);
int k3_cell_ops(void)
{
    for (unsigned int c = 0; c < 128; c++) {
        int upper = c >= 'A' && c <= 'Z';
        int lower = c >= 'a' && c <= 'z';
        int digit = c >= '0' && c <= '9';
        int space = c == ' ' || (c >= 9 && c <= 13);
        int hex = digit || (upper && c <= 'F') || (lower && c <= 'f');
        if (!!isupper(c) != upper || !!islower(c) != lower ||
            !!isalnum(c) != (upper || lower || digit) ||
            !!isxdigit(c) != hex || !!isspace(c) != space ||
            !!isprint(c) != (c >= 32 && c < 127))
            return 1;
        if (tolower(c) != (upper ? c + 32 : c) ||
            toupper(c) != (lower ? c - 32 : c) || toascii(c + 128) != c)
            return 2;
    }
    unsigned long high = 7625597484986UL;
    if (isalpha(high) || isspace(256) || !isupper(192) || !islower(255))
        return 3;
    unsigned int i = 65;
    if (!isalpha(i++) || i != 66) return 4;
    raw_cpu_write(k3_counter, high);
    if (raw_cpu_read(k3_counter) != high) return 5;
    if (raw_cpu_xchg(k3_counter, 27UL) != high) return 6;
    if (raw_cpu_add_return(k3_counter, 15UL) != 42) return 7;
    if (raw_cpu_cmpxchg(k3_counter, 42UL, 81UL) != 42 ||
        raw_cpu_read(k3_counter) != 81) return 8;
    return 0;
}
