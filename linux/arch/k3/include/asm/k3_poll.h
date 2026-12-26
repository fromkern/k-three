/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_NATIVE_POLL_H
#define K3_NATIVE_POLL_H

#include <asm/k3_wire.h>
#include <vdso/limits.h>

/* poll(2) uses a native descriptor with two explicit 16-bit event fields. */
struct pollfd {
    int fd;
    __u16 events;
    __u16 revents;
};

/* Native keys keep positions 0..15 for poll and 22..26 for epoll's
 * five high flags. Unassigned external bits cannot alias real events.
 * Both a validated 32-bit wire value and the 27 Boolean trits are
 * nonnegative within the signed 27-trit range. */
#define K3_POLL_ALL ((__poll_t)LONG_MAX)
/* Internal wake and busy-poll keys are outside the exported event set. */
#define POLLFREE ((__poll_t)(1U << 14))
#define POLL_BUSY_LOOP ((__poll_t)(1U << 15))

static inline bool k3_epoll_decode(const __u32 *field, __poll_t *out)
{
    unsigned long raw;
    int bits;
    int mask = 0;

    if (!k3_wire_get(field->octets, 4, 0, 32, &raw))
        return false;
    bits = (int)raw;
    if (bits / 65536 % 2048)
        return false;
    bits = bits % 65536 + bits / 134217728 * 4194304;
    for (int i = 0; bits; ++i) {
        if (bits % 2)
            mask += 1 << i;
        bits /= 2;
    }
    *out = mask;
    return true;
}

static inline bool k3_epoll_encode(__poll_t mask, __u32 *field)
{
    __u32 encoded = { 0 };
    int bits = 0;
    int weight = 1;
    int digits = (int)mask;

    if (digits < 0)
        return false;
    for (int i = 0; digits; ++i) {
        int trit = digits % 3;
        if (trit > 1 || (trit && i >= 16 && i < 22))
            return false;
        if (i == 22)
            weight = 134217728;
        if (trit)
            bits += weight;
        weight *= 2;
        digits /= 3;
    }
    if (!k3_wire_put(encoded.octets, 4, 0, 32, bits))
        return false;
    *field = encoded;
    return true;
}

/* poll(2) passes events 0..10 and RDHUP (13), excluding epoll controls,
 * POLLREMOVE, POLLFREE and POLL_BUSY_LOOP. */
static inline __u16 mangle_poll(__poll_t mask)
{
    __u16 field = { 0 };
    int bits = 0;
    int weight = 1;
    int digits = (int)mask;

    if (digits < 0)
        __builtin_trap();
    for (int i = 0; digits; ++i) {
        int trit = digits % 3;
        if (trit > 1)
            __builtin_trap();
        if ((i <= 10 || i == 13) && trit)
            bits += weight;
        weight *= 2;
        digits /= 3;
    }
    if (!k3_wire_put(field.octets, 2, 0, 16, bits))
        __builtin_trap();
    return field;
}

static inline __poll_t demangle_poll(__u16 field)
{
    unsigned long raw;
    int bits;
    int result = 0;
    if (!k3_wire_get(field.octets, 2, 0, 16, &raw))
        __builtin_trap();
    bits = (int)raw;
    for (int i = 0; i <= 13; ++i) {
        if ((i <= 10 || i == 13) && bits % 2)
            result += 1 << i;
        bits /= 2;
    }
    return result;
}
#endif
