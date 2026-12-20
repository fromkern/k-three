// SPDX-License-Identifier: EUPL-1.2
#include <linux/kstrtox.h>
#include <linux/limits.h>
#include <asm/k3_simple.h>
#include <asm/k3_math54.h>
#include <asm/k3_digit.h>

/* Unlike checked kstrto* calls, the legacy parsers return a prefix,
 * leave the first unconsumed character in *end and wrap on overflow.
 * No leading whitespace or '+' is consumed. */
__k3_u54 k3_simple_strntoull(const char *s, char **end, unsigned int base, size_t limit)
{
    __k3_u54 value = { 0 }, radix = { 0 };
    bool prefix = limit >= 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X');

    if (!base) {
        /* Linux detects the radix of the string before limiting consumption. */
        if (prefix && k3_digit_value(s[2]) < 16)
            base = 16;
        else
            base = limit && *s == '0' ? 8 : 10;
    }
    if (base == 16 && prefix) {
        s += 2;
        limit -= 2;
    }
    radix.low = base;
    while (limit) {
        unsigned int digit = k3_digit_value(*s);
        if (digit == 16 || digit >= base)
            break;
        k3_u54_mul_wrap(&value, &radix, &value);
        value.low += digit;
        if (value.low < digit)
            ++value.high;
        ++s;
        --limit;
    }
    if (end)
        *end = (char *)s;
    return value;
}

__k3_s54 k3_simple_strntoll(const char *s, char **end, unsigned int base, size_t limit)
{
    bool negative = limit && *s == '-';
    __k3_u54 value = k3_simple_strntoull(s + negative, end, base, limit - negative);
    __k3_s54 result;

    /* A negative low register represents the upper half of a natural
     * limb. Propagate its carry before applying the sign modulo 3^54. */
    result.low = (int)value.low;
    result.high = (int)(value.high + (result.low < 0));
    if (negative) {
        result.low = -result.low;
        result.high = -result.high;
    }
    return result;
}

unsigned long simple_strntoul(const char *s, char **end, unsigned int base, size_t limit)
{
    __k3_u54 value = k3_simple_strntoull(s, end, base, limit);
    return value.low;
}

unsigned long simple_strtoul(const char *s, char **end, unsigned int base)
{
    return simple_strntoul(s, end, base, INT_MAX);
}

long simple_strtol(const char *s, char **end, unsigned int base)
{
    if (*s == '-')
        return -(long)simple_strtoul(s + 1, end, base);
    return (long)simple_strtoul(s, end, base);
}

__k3_u54 simple_strtoull(const char *s, char **end, unsigned int base)
{
    return k3_simple_strntoull(s, end, base, INT_MAX);
}

__k3_s54 simple_strtoll(const char *s, char **end, unsigned int base)
{
    return k3_simple_strntoll(s, end, base, INT_MAX);
}
