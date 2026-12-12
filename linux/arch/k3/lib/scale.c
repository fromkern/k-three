/* SPDX-License-Identifier: EUPL-1.2 */
#include <asm/k3_scale.h>
#include <asm/k3_math54.h>

unsigned long reciprocal_scale(unsigned long value, unsigned long endpoint)
{
    __k3_u54 a = {value, 0}, b = {endpoint, 0}, zero = {0, 0}, result;
    if (!k3_u54_muladd_shr(&a, &b, &zero, 27, &result)) __builtin_trap();
    return result.low;
}

_Bool k3_in_range54(const __k3_u54 *value, const __k3_u54 *start, const __k3_u54 *length)
{
    unsigned long low = value->low - start->low;
    unsigned long high = value->high - start->high - (value->low < start->low);
    if (high != length->high) return high < length->high;
    return low < length->low;
}

/* Extend the prefix by one natural trit at a time. The trial root fits
 * one cell, so even the largest square always fits the wide product. */
unsigned long k3_sqrt54(const __k3_u54 *value)
{
    __k3_u54 zero = {0, 0}, square, trial = {0, 0};
    unsigned long place = 2541865828329UL, root = 0;
    while (place) {
        int digit = 2;
        while (digit) {
            trial.low = root + place * digit;
            if (!k3_u54_muladd_shr(&trial, &trial, &zero, 0, &square))
                __builtin_trap();
            if (square.high < value->high ||
                (square.high == value->high && square.low <= value->low)) {
                root = trial.low;
                break;
            }
            digit--;
        }
        place /= 3UL;
    }
    return root;
}

unsigned long int_sqrt(unsigned long value)
{
    __k3_u54 input = {value, 0};
    return k3_sqrt54(&input);
}

/* Unsigned exponentiation wraps modulo 3^54. */
__k3_u54 k3_pow54(const __k3_u54 *base, unsigned int exponent)
{
    __k3_u54 factor = *base, result = {1, 0};
    while (exponent) {
        if (exponent % 2U) k3_u54_mul_wrap(&result, &factor, &result);
        exponent /= 2U;
        if (exponent) k3_u54_mul_wrap(&factor, &factor, &factor);
    }
    return result;
}

__k3_u54 int_pow(unsigned long base, unsigned int exponent)
{
    __k3_u54 input = {base, 0};
    return k3_pow54(&input, exponent);
}

/* Decimal digits only, with leading spaces and no terminating NUL, as
 * required by num_to_str. 3^54 - 1 has 26 decimal digits. */
int k3_num_to_str54(char *buf, int size, const __k3_u54 *num, unsigned int width)
{
    if (size <= 0 || width > (unsigned int)size) return 0;
    __k3_u54 remaining = *num;
    char digits[26];
    int length = 0;
    do {
        digits[length++] = '0' + k3_u54_div_word(&remaining, 10UL);
    } while (remaining.low || remaining.high);
    if (length > size) return 0;
    int count = 0;
    while (count + length < (int)width) buf[count++] = ' ';
    while (length) buf[count++] = digits[--length];
    return count;
}

int num_to_str(char *buf, int size, unsigned long value, unsigned int width)
{
    __k3_u54 input = {value, 0};
    return k3_num_to_str54(buf, size, &input, width);
}
