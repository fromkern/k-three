/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_PTRACE_OPTIONS_H
#define K3_PTRACE_OPTIONS_H
#include <asm/k3_task_flags.h>
#include <asm/k3_wire.h>
#include <vdso/limits.h>

/* An invalid trit must not be normalized by a lattice operation before
 * the attach and setoptions paths choose their distinct error codes. */
static inline bool k3_ptrace_options_valid(unsigned long data)
{
    unsigned long allowed = PTRACE_O_MASK;
    while (data) {
        if (data % 3 > allowed % 3)
            return false;
        data /= 3;
        allowed /= 3;
    }
    return true;
}

static inline unsigned int k3_ptrace_replace(unsigned int old, unsigned long data)
{
    unsigned long keep = k3_flags_word_clear(old, PTRACE_O_MASK << PT_OPT_FLAG_SHIFT);
    return keep | (data << PT_OPT_FLAG_SHIFT);
}

/* The external peeksiginfo record has little-endian octets. An offset
 * outside the pointer domain selects no entries. Malformed octets and
 * negative record counts are errors, even with a very large offset. */
static inline int k3_peek_args(const struct ptrace_peeksiginfo_args *arg,
                               unsigned long *offset, int *count, bool *shared)
{
    unsigned long flags, nr, low, high;
    if (!k3_wire_get(arg->flags.octets, 4, 0, 32, &flags) ||
        !k3_wire_get(arg->nr.octets, 4, 0, 32, &nr) ||
        !k3_wire_get(arg->off.octets, 8, 0, 32, &low) ||
        !k3_wire_get(arg->off.octets, 8, 32, 32, &high) ||
        flags > PTRACE_PEEKSIGINFO_SHARED || nr >= 2147483648UL)
        return -EINVAL;
    if (high > (ULONG_MAX - low) / 4294967296UL)
        return 0;
    *offset = high * 4294967296UL + low;
    *count = nr;
    *shared = flags;
    return 1;
}
#endif
