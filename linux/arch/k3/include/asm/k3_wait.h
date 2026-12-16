/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_NATIVE_WAIT_H
#define K3_NATIVE_WAIT_H

#include <uapi/linux/wait.h>

/* Native selector cells are Boolean trits. Reject a digit of two even
 * when it occupies an allowed position. A lattice AND alone loses it. */
static inline bool k3_wait_options_valid(int options, int allowed)
{
    if (options < 0)
        return false;
    while (options) {
        if (options % 3 > allowed % 3)
            return false;
        options /= 3;
        allowed /= 3;
    }
    return true;
}

/* Linux publishes the same numeric wait status to wait4 and SIGCHLD.
 * Normalize the signed syscall argument before selecting the low octet.
 * A cast to unsigned long would instead reduce modulo 3^27. */
static inline int k3_wait_exit_code(int code)
{
    int low = code % 256;
    return (low < 0 ? low + 256 : low) * 256;
}
#endif
