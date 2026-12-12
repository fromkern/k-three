/* SPDX-License-Identifier: EUPL-1.2 */
#include <asm/k3_log.h>

unsigned int k3_log_order(unsigned long cells)
{
    unsigned int order = 0;
    if (!cells) __builtin_trap();
    while (cells != 1) {
        if (cells % 3UL) __builtin_trap();
        cells /= 3UL;
        order++;
    }
    return order;
}

unsigned long k3_log_capacity(unsigned long requested)
{
    if (!requested) return 0;
    if (requested > K3_LOG_MAX_REQUEST) requested = K3_LOG_MAX_REQUEST;
    unsigned long capacity = 1;
    while (capacity < requested) capacity *= 3UL;
    return capacity;
}

/* Parse the boot parameter in native cells. Accept decimal, octal and
 * hexadecimal and the kernel's K..E suffixes. Saturate before overflow,
 * retaining a value above the limit for the caller's clamp diagnostic. */
_Bool k3_log_parse_size(const char *arg, unsigned long *out)
{
    int base = 10, digits = 0;
    long value = 0;
    if (arg[0] == '0') {
        base = 8;
        if (arg[1] == 'x' || arg[1] == 'X') { base = 16; arg += 2; }
    }
    while (*arg) {
        int c = *arg, digit;
        if (c >= '0' && c <= '9') digit = c - '0';
        else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
        else break;
        if (digit >= base) break;
        if (value <= 2147483648L) value = value * base + digit;
        digits = 1;
        arg++;
    }
    if (!digits) return 0;
    if (*arg) {
        int count = 0;
        switch (*arg) {
        case 'e': case 'E': count = 6; break;
        case 'p': case 'P': count = 5; break;
        case 't': case 'T': count = 4; break;
        case 'g': case 'G': count = 3; break;
        case 'm': case 'M': count = 2; break;
        case 'k': case 'K': count = 1; break;
        default: return 0;
        }
        if (arg[1]) return 0;
        while (count && value <= 2147483648L) {
            value *= 1024;
            count--;
        }
    }
    if (value > 2147483648L) value = 2147483649L;
    *out = (unsigned long)value;
    return 1;
}
