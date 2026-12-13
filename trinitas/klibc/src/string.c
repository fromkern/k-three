/* SPDX-License-Identifier: EUPL-1.2 */
#include "trklibc.h"
long tr_strlen(const char *text)
{
    long n = 0;
    if (!text) return -TR_EINVAL;
    while (text[n]) {
        if (n == TR_WORD_MAX) return -TR_ERANGE;
        n++;
    }
    return n;
}
long tr_strnlen(const char *text, long capacity)
{
    long n;
    if (!text || capacity < 0 || capacity > TR_WORD_MAX) return -TR_EINVAL;
    for (n = 0; n < capacity; n++) if (!text[n]) return n;
    return capacity;
}
int tr_strcmp(const char *a, const char *b)
{
    long n = 0;
    while (a[n] && a[n] == b[n]) n++;
    return a[n] < b[n] ? -1 : a[n] > b[n];
}
int tr_strncmp(const char *a, const char *b, long count)
{
    long n;
    for (n = 0; n < count; n++) {
        if (a[n] != b[n]) return a[n] < b[n] ? -1 : 1;
        if (!a[n]) return 0;
    }
    return 0;
}
int tr_strcpy_checked(char *out, long capacity, const char *text)
{
    long n;
    if (!out || !text || capacity <= 0 || capacity > TR_WORD_MAX) return -TR_EINVAL;
    n = tr_strnlen(text, capacity);
    if (n == capacity) return -TR_ERANGE;
    tr_memmove(out, text, n + 1);
    return 0;
}
char *tr_memcpy(char *out, const char *input, long count)
{
    long n;
    if (count < 0 || count > TR_WORD_MAX || (!out && count) || (!input && count)) return 0;
    for (n = 0; n < count; n++) out[n] = input[n];
    return out;
}
char *tr_memmove(char *out, const char *input, long count)
{
    long n;
    int backwards = 0;
    if (count < 0 || count > TR_WORD_MAX || (!out && count) || (!input && count)) return 0;
    /* Equality identifies overlap without ordering unrelated host C pointers. */
    for (n = 1; n < count; n++) if (out == input + n) { backwards = 1; break; }
    if (backwards) {
        for (n = count; n > 0; n--) out[n - 1] = input[n - 1];
    } else {
        for (n = 0; n < count; n++) out[n] = input[n];
    }
    return out;
}
char *tr_memset(char *out, int value, long count)
{
    long n;
    if (count < 0 || count > TR_WORD_MAX || (!out && count)) return 0;
    for (n = 0; n < count; n++) out[n] = (char)value;
    return out;
}
int tr_memcmp(const char *a, const char *b, long count)
{
    long n;
    for (n = 0; n < count; n++) if (a[n] != b[n]) return a[n] < b[n] ? -1 : 1;
    return 0;
}
int tr_parse_long(const char *text, long *value)
{
    int negative = 0;
    long n = 0;
    long result = 0;
    if (!text || !value) return -TR_EINVAL;
    if (text[n] == '-' || text[n] == '+') { negative = text[n] == '-'; n++; }
    if (!text[n]) return -TR_EINVAL;
    while (text[n]) {
        int digit = text[n] - '0';
        if (digit < 0 || digit > 9) return -TR_EINVAL;
        if (result > (TR_WORD_MAX - digit) / 10) return -TR_ERANGE;
        result = result * 10 + digit;
        n++;
    }
    *value = negative ? -result : result;
    return 0;
}
int tr_format_long(long value, char *out, long capacity)
{
    char digits[14];
    long magnitude;
    int n = 0;
    int at = 0;
    int negative;
    if (!out || capacity <= 0 || value < TR_WORD_MIN || value > TR_WORD_MAX) return -TR_EINVAL;
    negative = value < 0;
    magnitude = negative ? -value : value;
    do { digits[n++] = (char)('0' + magnitude % 10); magnitude /= 10; } while (magnitude);
    if (capacity <= n + negative) return -TR_ERANGE;
    if (negative) out[at++] = '-';
    while (n) out[at++] = digits[--n];
    out[at] = 0;
    return at;
}
