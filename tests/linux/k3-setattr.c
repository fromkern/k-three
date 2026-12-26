// SPDX-License-Identifier: GPL-2.0
#include <linux/sched/signal.h>
#include <linux/fs.h>
#include <asm/k3_libfs.h>
#include <asm/k3_open.h>

/* upstream file size limit */

int main(void)
{
    loff_t last = { LONG_MAX, 0 };
    loff_t first_high = { LONG_MIN, 1 };
    loff_t next_word = { 0, 1 };
    loff_t largest = { LONG_MAX, LONG_MAX };
    unsigned long attr = ATTR_SIZE | ATTR_KILL_PRIV | ATTR_KILL_SGID;

    if (k3_size_exceeds_rlimit(last, LONG_MAX) ||
        !k3_size_exceeds_rlimit(first_high, LONG_MAX) ||
        k3_size_exceeds_rlimit(first_high, LONG_MAX + 1UL) ||
        !k3_size_exceeds_rlimit(next_word, ULONG_MAX - 1) ||
        k3_size_exceeds_rlimit(largest, RLIM_INFINITY))
        return 1;
    if (k3_flags_word_clear(attr, ATTR_KILL_PRIV) != (ATTR_SIZE | ATTR_KILL_SGID) ||
        k3_flags_word_clear(attr, ATTR_KILL_SGID | ATTR_KILL_SUID) !=
        (ATTR_SIZE | ATTR_KILL_PRIV))
        return 2;
    for (unsigned int flags = 0; flags < 8; flags++) {
        umode_t mode = S_IFREG + 0755 + flags * 01000;
        umode_t cleared = k3_abi_drop(k3_abi_drop(mode, S_ISGID), S_ISUID);

        if (is_sxid(mode) != (flags >= 2) || !k3_abi_has(mode, S_IXGRP) ||
            cleared != S_IFREG + 0755 + (flags % 2) * 01000)
            return 3;
    }
    return 42;
}
