/* SPDX-License-Identifier: EUPL-1.2 */
#include <asm/k3_time_wire.h>
#include <asm/k3_wire.h>
#define HALF_BASE 4294967296UL
#define SIGN_MARK 2147483648UL

/* Negate a nonzero external bit pattern in two 32-bit fields. */
static void negate_fields(unsigned long *low, unsigned long *high)
{
    if (*low) {
        *low = HALF_BASE - *low;
        *high = HALF_BASE - 1 - *high;
    } else {
        *high = HALF_BASE - *high;
    }
}

_Bool k3_time_decode_le64(const __s64 *field, time64_t *out)
{
    unsigned long low, high;
    __k3_u54 radix = {HALF_BASE, 0};
    __k3_u54 top, tail, magnitude;
    if (!k3_wire_get(field->octets, 8, 0, 32, &low) ||
        !k3_wire_get(field->octets, 8, 32, 32, &high)) return 0;
    int negative = high >= SIGN_MARK;
    if (negative) negate_fields(&low, &high);
    top.low = high;
    top.high = 0;
    tail.low = low;
    tail.high = 0;
    if (!k3_u54_muladd_shr(&top, &radix, &tail, 0, &magnitude)) __builtin_trap();
    k3_s54_from_magnitude(&magnitude, negative, out);
    return 1;
}

_Bool k3_time_encode_le64(const time64_t *value, __s64 *field)
{
    __k3_u54 magnitude;
    int negative = k3_s54_magnitude(value, &magnitude);
    unsigned long low = k3_u54_div_word(&magnitude, HALF_BASE);
    unsigned long high = magnitude.low;
    if (magnitude.high || high > SIGN_MARK ||
        (high == SIGN_MARK && (!negative || low))) return 0;
    if (negative) negate_fields(&low, &high);
    unsigned char bytes[8] = {0};
    if (!k3_wire_put(bytes, 8, 0, 32, low) ||
        !k3_wire_put(bytes, 8, 32, 32, high)) __builtin_trap();
    int i = 0;
    while (i < 8) { field->octets[i] = bytes[i]; i++; }
    return 1;
}
