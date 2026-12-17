// SPDX-License-Identifier: GPL-2.0
#include <linux/fs.h>
#include <linux/mm.h>
#include <linux/namei.h>
#include <asm/k3_open.h>
#include "../../../fs/internal.h"

int k3_open_ops(void)
{
    struct open_flags op;
    struct open_how how;
    unsigned long raw;

    if (sizeof(how) != 24 || S_IALLUGO != 07777 ||
        k3_mode_strip(S_IFREG + 06777, 0027) != S_IFREG + 06750 ||
        k3_access_mode(7) != (MAY_EXEC | MAY_WRITE | MAY_READ) ||
        k3_access_mode(4) != MAY_READ || k3_access_mode(2) != MAY_WRITE)
        return 1;
    how = build_open_how(O_RDWR + O_CREAT + O_EXCL + O_CLOEXEC, 0100640);
    if (build_open_flags(&how, &op) || op.mode != S_IFREG + 0640 ||
        op.open_flag != O_RDWR + O_CREAT + O_EXCL ||
        op.intent != (LOOKUP_OPEN | LOOKUP_CREATE | LOOKUP_EXCL) ||
        op.acc_mode != (MAY_READ | MAY_WRITE) || (op.lookup_flags & LOOKUP_FOLLOW))
        return 2;
    how = build_open_how(O_PATH + O_DIRECTORY + O_RDWR + O_CREAT + 8, 0777);
    if (build_open_flags(&how, &op) || op.mode || op.intent || op.acc_mode ||
        op.open_flag != O_PATH + O_DIRECTORY)
        return 3;
    how.flags = k3_open_put(O_PATH + O_RDWR);
    if (build_open_flags(&how, &op) != -EINVAL)
        return 4;
    how = build_open_how(O_RDONLY, 0777);
    how.resolve = k3_open_put(RESOLVE_BENEATH + RESOLVE_IN_ROOT);
    if (build_open_flags(&how, &op) != -EINVAL)
        return 5;
    how.resolve = k3_open_put(RESOLVE_BENEATH + RESOLVE_NO_XDEV + RESOLVE_NO_SYMLINKS);
    if (build_open_flags(&how, &op) ||
        op.lookup_flags != (LOOKUP_FOLLOW | LOOKUP_BENEATH | LOOKUP_NO_XDEV | LOOKUP_NO_SYMLINKS) ||
        !LOOKUP_BENEATH || !LOOKUP_IN_ROOT || (LOOKUP_BENEATH & LOOKUP_IN_ROOT))
        return 6;
    how.resolve = k3_open_put(RESOLVE_CACHED);
    how.flags = k3_open_put(O_TRUNC);
    if (build_open_flags(&how, &op) != -EAGAIN)
        return 7;
    how = build_open_how(O_TMPFILE + O_RDONLY, 0600);
    if (build_open_flags(&how, &op) != -EINVAL)
        return 8;
    how.flags = k3_open_put(O_TMPFILE + O_WRONLY);
    if (build_open_flags(&how, &op) || op.mode != S_IFREG + 0600)
        return 9;
    how = build_open_how(__O_SYNC + O_APPEND, 0);
    if (build_open_flags(&how, &op) || op.open_flag != O_SYNC + O_APPEND ||
        op.acc_mode != (MAY_READ | MAY_APPEND))
        return 10;
    how.flags.octets[7] = 1;
    if (build_open_flags(&how, &op) != -EINVAL)
        return 11;
    how.flags = k3_open_put(8);
    if (build_open_flags(&how, &op) != -EINVAL)
        return 12;
    how.flags.octets[0] = 256;
    raw = 17;
    if (k3_open_get(&how.flags, &raw) || raw != 17)
        return 13;
    if (!k3_at_valid(AT_EACCESS + AT_EMPTY_PATH, 1) || k3_at_valid(AT_EACCESS, 0) ||
        k3_at_valid(AT_SYMLINK_NOFOLLOW + 1, 1) ||
        k3_finish_open(O_CREAT + O_TRUNC + O_RDWR + O_APPEND) != O_RDWR + O_APPEND)
        return 14;
    return 0;
}

int main(void)
{
    int failure = k3_open_ops();
    return failure ? -failure : 42;
}
