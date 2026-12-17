/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_OPEN_H
#define K3_OPEN_H
#include <asm/k3_wire.h>
#include <linux/fs.h>
#include <linux/fcntl.h>
#include <uapi/linux/openat2.h>

/* O_*, AT_* and RESOLVE_* retain the published numeric ABI. A selector
 * here is a single power of two, not an internal T27 flag mask. */
static inline _Bool k3_abi_has(unsigned long value, unsigned long selector)
{
    return (value / selector) % 2;
}

static inline unsigned long k3_abi_enable(unsigned long value, unsigned long selector)
{
    return k3_abi_has(value, selector) ? value : value + selector;
}

static inline unsigned long k3_abi_drop(unsigned long value, unsigned long selector)
{
    return k3_abi_has(value, selector) ? value - selector : value;
}

static inline _Bool k3_at_valid(unsigned long flags, _Bool access)
{
    flags = k3_abi_drop(flags, AT_SYMLINK_NOFOLLOW);
    flags = k3_abi_drop(flags, AT_EMPTY_PATH);
    return !flags || (access && flags == AT_EACCESS);
}

static inline _Bool k3_open_get(const __u64 *field, unsigned long *out)
{
    unsigned long high;
    return k3_wire_get(field->octets, 8, 32, 32, &high) && !high &&
           k3_wire_get(field->octets, 8, 0, 32, out);
}

static inline __u64 k3_open_put(unsigned long value)
{
    __u64 field = { 0 };
    if (!k3_wire_put(field.octets, 8, 0, 32, value))
        __builtin_trap();
    return field;
}

static inline _Bool k3_open_creates(unsigned long flags)
{
    return k3_abi_has(flags, O_CREAT) || k3_abi_has(flags, __O_TMPFILE);
}

static inline unsigned long k3_path_flags(unsigned long flags)
{
    return O_PATH + (k3_abi_has(flags, O_DIRECTORY) ? O_DIRECTORY : 0) +
           (k3_abi_has(flags, O_NOFOLLOW) ? O_NOFOLLOW : 0) +
           (k3_abi_has(flags, O_CLOEXEC) ? O_CLOEXEC : 0);
}

_Static_assert(O_NDELAY == O_NONBLOCK && VALID_OPEN_FLAGS == 2 * __O_TMPFILE - O_CREAT + 3,
               "update T27 flag decoding for changed Linux open flags");
_Static_assert(VALID_RESOLVE_FLAGS == 2 * RESOLVE_CACHED - 1,
               "update T27 resolve validation");

/* Legacy open ignores unknown bits. Access mode and the continuous
 * O_CREAT .. __O_TMPFILE range are the only defined positions. */
static inline unsigned long k3_legacy_flags(int raw)
{
    int residue = raw % (2 * __O_TMPFILE);
    if (residue < 0)
        residue += 2 * __O_TMPFILE;
    return residue / O_CREAT * O_CREAT + residue % 4;
}

static inline _Bool k3_open_valid(unsigned long flags)
{
    return flags < 2 * __O_TMPFILE && flags % O_CREAT < 4;
}

static inline unsigned long k3_finish_open(unsigned long flags)
{
    /* Clear the four consecutive creation flags from O_CREAT to O_TRUNC. */
    return flags / O_APPEND * O_APPEND + flags % O_CREAT;
}

static inline int k3_access_mode(unsigned int mode)
{
    return ((mode % 2) ? MAY_EXEC : 0) |
           ((mode / 2 % 2) ? MAY_WRITE : 0) |
           ((mode / 4 % 2) ? MAY_READ : 0);
}
#endif
