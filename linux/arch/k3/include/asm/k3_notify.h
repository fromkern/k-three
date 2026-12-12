/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_NATIVE_NOTIFY_H
#define K3_NATIVE_NOTIFY_H
#include <asm/k3_err.h>

/* The chain tests (ret & NOTIFY_STOP_MASK) with trit-wise minimum.
 * Every status position must therefore be zero or positive. Represent
 * each of the eight base-three payload digits by a pair of flag trits:
 * 0 -> 00, 1 -> 01, 2 -> 10. Position 16 independently stops traversal. */
#define NOTIFY_DONE 0
#define NOTIFY_OK 1
#define NOTIFY_STOP_MASK (1 << 16)
#define NOTIFY_BAD (NOTIFY_STOP_MASK + 3)
#define NOTIFY_STOP (NOTIFY_STOP_MASK + NOTIFY_OK)
_Static_assert(K3_MAX_ERRNO + 1 < 6561, "notifier payload exceeds eight trits");

static inline int notifier_from_errno(int err)
{
    if (!err) return NOTIFY_OK;
    if (err > 0 || err < -K3_MAX_ERRNO) __builtin_trap();
    int code = 1 - err;
    int result = NOTIFY_STOP_MASK;
    int weight = 1;
    while (code) {
        int digit = code % 3;
        if (digit) result += digit == 1 ? weight : weight * 3;
        code /= 3;
        weight *= 9;
    }
    return result;
}
static inline int notifier_to_errno(int ret)
{
    int code = 0;
    int weight = 1;
    if (ret >= NOTIFY_STOP_MASK) ret -= NOTIFY_STOP_MASK;
    if (ret < 0 || ret >= NOTIFY_STOP_MASK) __builtin_trap();
    while (ret) {
        int pair = ret % 9;
        if (pair == 1) code += weight;
        else if (pair == 3) code += 2 * weight;
        else if (pair) __builtin_trap();
        ret /= 9;
        weight *= 3;
    }
    return code > NOTIFY_OK ? NOTIFY_OK - code : 0;
}
#endif
