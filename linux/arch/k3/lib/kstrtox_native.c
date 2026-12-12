/* SPDX-License-Identifier: EUPL-1.2 */
#include <asm/k3_kstrtox.h>
#include <asm/k3_math54.h>
#include <asm/k3_wire.h>

/* Linux errno values, also checked against the configured kernel headers. */
#define K3_EINVAL 22
#define K3_ERANGE 34
#define K3_MAG_MAX 3812798742493UL

static int digit_value(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return 16;
}

static int parse_magnitude(const char *s, unsigned int base, __k3_u54 *out)
{
    if (base && (base < 2 || base > 16)) return -K3_EINVAL;
    int prefix = s[0] == '0' && (s[1] == 'x' || s[1] == 'X');
    if (!base) {
        if (prefix && digit_value(s[2]) < 16) base = 16;
        else base = *s == '0' ? 8 : 10;
    }
    if (base == 16 && prefix) s += 2;
    const char *first = s;
    __k3_u54 value = {0, 0}, radix = {base, 0}, digit = {0, 0};
    while (1) {
        digit.low = digit_value(*s);
        if (digit.low >= base) break;
        if (!k3_u54_muladd_shr(&value, &radix, &digit, 0, &value))
            return -K3_ERANGE;
        s++;
    }
    if (s == first) return -K3_EINVAL;
    if (*s == '\n') s++;
    if (*s) return -K3_EINVAL;
    out->low = value.low;
    out->high = value.high;
    return 0;
}

int kstrtoull(const char *s, unsigned int base, __k3_u54 *out)
{
    if (*s == '+') s++;
    return parse_magnitude(s, base, out);
}

int kstrtoll(const char *s, unsigned int base, __k3_s54 *out)
{
    int negative = *s == '-';
    if (negative || *s == '+') s++;
    __k3_u54 value;
    int status = parse_magnitude(s, base, &value);
    if (status) return status;
    if (value.high > K3_MAG_MAX ||
        (value.high == K3_MAG_MAX && value.low > K3_MAG_MAX)) return -K3_ERANGE;
    k3_s54_from_magnitude(&value, negative, out);
    return 0;
}

int kstrtoul(const char *s, unsigned int base, unsigned long *out)
{
    __k3_u54 value;
    int status = kstrtoull(s, base, &value);
    if (status) return status;
    if (value.high) return -K3_ERANGE;
    *out = value.low;
    return 0;
}

int kstrtol(const char *s, unsigned int base, long *out)
{
    __k3_s54 value;
    int status = kstrtoll(s, base, &value);
    if (status) return status;
    if (value.high) return -K3_ERANGE;
    *out = value.low;
    return 0;
}

int kstrtouint(const char *s, unsigned int base, unsigned int *out)
{
    unsigned long value;
    int status = kstrtoul(s, base, &value);
    if (!status) *out = value;
    return status;
}

int kstrtoint(const char *s, unsigned int base, int *out)
{
    long value;
    int status = kstrtol(s, base, &value);
    if (!status) *out = value;
    return status;
}

/* External records only. Split the magnitude into at most two octet
 * groups. The most negative signed value is the one extra magnitude. */
static int parse_wire(const char *s, unsigned int base, unsigned char *out,
                      int cells, int is_signed)
{
    int negative = is_signed && *s == '-';
    if (negative || *s == '+') s++;
    __k3_u54 value;
    int status = parse_magnitude(s, base, &value);
    if (status) return status;
    unsigned long low = k3_u54_div_word(&value, 4294967296UL);
    unsigned long high = value.low;
    if (value.high || high >= 4294967296UL || (cells < 8 && high))
        return -K3_ERANGE;
    unsigned long limit = cells == 1 ? 256UL : cells == 2 ? 65536UL : 4294967296UL;
    unsigned long top = cells == 8 ? high : low;
    if (is_signed) limit /= 2UL;
    if (top > limit || (top == limit && (!negative || (cells == 8 && low))))
        return -K3_ERANGE;
    unsigned char bytes[8] = {0};
    if (!k3_wire_put(bytes, 8, 0, cells < 4 ? cells * 8 : 32, low))
        __builtin_trap();
    if (cells == 8 && !k3_wire_put(bytes, 8, 32, 32, high))
        __builtin_trap();
    int i = 0, carry = 1;
    while (i < cells) {
        int octet = bytes[i];
        if (negative) {
            octet = 255 - octet + carry;
            carry = octet == 256;
            if (carry) octet = 0;
        }
        out[i] = octet;
        i++;
    }
    return 0;
}

#define K3_WIRE_PARSER(name, type, sign) \
    int name(const char *s, unsigned int base, type *out) \
    { return parse_wire(s, base, out->octets, sizeof(type), sign); }
K3_WIRE_PARSER(kstrtou8, u8, 0)
K3_WIRE_PARSER(kstrtos8, s8, 1)
K3_WIRE_PARSER(kstrtou16, u16, 0)
K3_WIRE_PARSER(kstrtos16, s16, 1)
K3_WIRE_PARSER(kstrtou32, u32, 0)
K3_WIRE_PARSER(kstrtos32, s32, 1)
K3_WIRE_PARSER(kstrtou64, u64, 0)
K3_WIRE_PARSER(kstrtos64, s64, 1)
