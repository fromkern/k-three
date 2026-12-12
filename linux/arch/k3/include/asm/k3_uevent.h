/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_UEVENT_H
#define K3_NATIVE_UEVENT_H
#include <asm/k3_atomic54.h>

/* SEQNUM is an unsigned decimal field shared with sysfs and netlink.
 * Its external limit is 2^64 - 1, expressed in two native radix-3^27
 * limbs. Only publication requires IRQ exclusion, formatting does not. */
#define K3_UEVENT_DIGITS 21

static inline void k3_uevent_seq(k3_atomic54_t *counter, _Bool advance,
                                 char *text)
{
    __k3_s54 old = k3_atomic54_read(counter);
    __k3_u54 n;
    for (;;) {
        if (k3_s54_magnitude(&old, &n))
            __builtin_trap();
        if (!advance)
            break;
        if (n.high == 2419055 && n.low == 4349664324330UL) {
            n.low = 0;
            n.high = 0;
        } else {
            __k3_u54 one = { 1, 0 };
            if (!k3_u54_add(&n, &one, &n))
                __builtin_trap();
        }
        __k3_s54 next;
        k3_s54_from_magnitude(&n, 0, &next);
        if (k3_atomic54_try_cmpxchg(counter, &old, next))
            break;
    }

    unsigned int count = 0;
    do {
        if (count == K3_UEVENT_DIGITS - 1)
            __builtin_trap();
        text[count++] = '0' + k3_u54_div_word(&n, 10);
    } while (n.low || n.high);
    text[count] = 0;
    for (unsigned int i = 0; i < count / 2; i++) {
        char t = text[i];
        text[i] = text[count - 1 - i];
        text[count - 1 - i] = t;
    }
}
#endif
