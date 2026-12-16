/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_CLONE_ARGS_H
#define K3_CLONE_ARGS_H
#include <asm/k3_clone.h>
#include <asm/k3_wire.h>
#include <vdso/limits.h>

/* Numeric legacy syscall selectors are distinct from native trit masks. */
static inline bool k3_clone_has(unsigned long value, unsigned long selector)
{
    return (value / selector) % 2;
}

static inline unsigned long k3_clone_add(unsigned long value, unsigned long selector)
{
    return k3_clone_has(value, selector) ? value : value + selector;
}

/* Convert the full unsigned T27 domain, including high user addresses.
 * Split at the external octet boundary, never shift a T27 word by 32. */
static inline __u64 k3_clone_encode(unsigned long value)
{
    __u64 result = { 0 };
    if (!k3_wire_put(result.octets, 8, 0, 32, value % 4294967296UL) ||
        !k3_wire_put(result.octets, 8, 32, 32, value / 4294967296UL))
        __builtin_trap();
    return result;
}

static inline bool k3_clone_decode(const __u64 *field, unsigned long *out)
{
    unsigned long low, high;
    if (!k3_wire_get(field->octets, 8, 0, 32, &low) ||
        !k3_wire_get(field->octets, 8, 32, 32, &high) ||
        high > (ULONG_MAX - low) / 4294967296UL)
        return false;
    *out = high * 4294967296UL + low;
    return true;
}

static inline __u64 k3_thread_flags(unsigned long value)
{
    value -= value % 256;
    return k3_clone_encode(k3_clone_add(k3_clone_add(value, CLONE_VM), CLONE_UNTRACED));
}

/* clone3 reserves 0..6 and 34..63. Bit 7 denotes a time namespace. */
static inline bool k3_clone3_valid(const __u64 *field, int signal)
{
    int reserved;
    if (!k3_wire_any(field->octets, 8, 34, 30, &reserved) || reserved ||
        !k3_wire_any(field->octets, 8, 0, 7, &reserved) || reserved)
        return false;
    if (k3_clone_requested(field, K3_CLONE_DETACHED) ||
        (k3_clone_requested(field, K3_CLONE_SIGHAND) &&
         k3_clone_requested(field, K3_CLONE_CLEAR_SIGHAND)))
        return false;
    return !signal || !(k3_clone_requested(field, K3_CLONE_THREAD) ||
                        k3_clone_requested(field, K3_CLONE_PARENT));
}
/* unshare accepts selectors 7..11, 16..18, and 25..30 only. */
static inline bool k3_unshare_valid(unsigned long value)
{
    return value % CLONE_NEWTIME == 0 &&
           (value % CLONE_THREAD) / CLONE_PIDFD == 0 &&
           (value % CLONE_NEWCGROUP) / CLONE_SETTLS == 0 &&
           value < CLONE_IO;
}

/* User namespaces are credential-owned, outside nsproxy. */
static inline bool k3_clone_new_nsproxy(const __u64 *field)
{
    struct k3_clone_flags f;
    bitmap_from_arr64(f.words, field, 64);
    return test_bit(K3_CLONE_NEWNS, f.words) || test_bit(K3_CLONE_NEWUTS, f.words) ||
           test_bit(K3_CLONE_NEWIPC, f.words) || test_bit(K3_CLONE_NEWPID, f.words) ||
           test_bit(K3_CLONE_NEWNET, f.words) || test_bit(K3_CLONE_NEWCGROUP, f.words) ||
           test_bit(K3_CLONE_NEWTIME, f.words);
}

static inline bool k3_setns_valid(unsigned long flags)
{
    /* Nonempty subset of 7, 17, and 25..30. */
    return flags && flags % CLONE_NEWTIME == 0 &&
           (flags % CLONE_NEWNS) / CLONE_VM == 0 &&
           (flags % CLONE_NEWCGROUP) / CLONE_SYSVSEM == 0 &&
           flags < CLONE_IO;
}
#endif
