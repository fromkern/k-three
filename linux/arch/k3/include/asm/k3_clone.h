/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_CLONE_H
#define K3_CLONE_H

#include <asm/k3_bitmap.h>
#include <uapi/linux/sched.h>

/* clone3's UAPI supplies 64 individual selectors. Keep the entire bitmap
 * (including reserved positions) across the octet to trit boundary. */
struct k3_clone_flags {
    unsigned long words[3];
};
enum {
    K3_CLONE_NEWTIME = 7,
    K3_CLONE_VM = 8,
    K3_CLONE_FS = 9,
    K3_CLONE_FILES = 10,
    K3_CLONE_SIGHAND = 11,
    K3_CLONE_PIDFD = 12,
    K3_CLONE_PTRACE = 13,
    K3_CLONE_VFORK = 14,
    K3_CLONE_PARENT = 15,
    K3_CLONE_THREAD = 16,
    K3_CLONE_NEWNS = 17,
    K3_CLONE_SYSVSEM = 18,
    K3_CLONE_PARENT_SETTID = 20,
    K3_CLONE_CHILD_CLEARTID = 21,
    K3_CLONE_DETACHED = 22,
    K3_CLONE_UNTRACED = 23,
    K3_CLONE_CHILD_SETTID = 24,
    K3_CLONE_NEWCGROUP = 25,
    K3_CLONE_NEWUTS = 26,
    K3_CLONE_NEWIPC = 27,
    K3_CLONE_NEWUSER = 28,
    K3_CLONE_NEWPID = 29,
    K3_CLONE_NEWNET = 30,
    K3_CLONE_CLEAR_SIGHAND = 32,
    K3_CLONE_INTO_CGROUP = 33
};

static inline _Bool k3_clone_requested(const __u64 *field, unsigned int index)
{
    struct k3_clone_flags flags;
    if (index >= 64)
        __builtin_trap();
    bitmap_from_arr64(flags.words, field, 64);
    return test_bit(index, flags.words);
}

/* setns and unshare take the numeric syscall selector, not clone3's
 * octet record. Do not apply trit AND to binary UAPI field values. */
static inline _Bool k3_clone_user_requested(unsigned long flags)
{
    return (flags / CLONE_NEWUSER) % 2;
}
#endif
