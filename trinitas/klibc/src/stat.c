/* SPDX-License-Identifier: EUPL-1.2 */
#include "trlinux.h"

/* Linux statx v0, as encoded by arch/k3/include/asm/k3_statx.h. */
static unsigned long field(const unsigned char *p, int width)
{
    unsigned long value = 0;
    while (width) value = value * 256 + p[--width];
    return value;
}

long tr_stat_at(long fd, const char *path, long flags, struct tr_stat *st)
{
    unsigned char record[256];
    struct k3_statx_tail args;
    long result;
    unsigned long mask;

    args.flags = flags;
    args.mask = 2047; /* STATX_BASIC_STATS */
    args.result = record;
    result = tr_syscall(__NR_statx, fd, (long)path, (long)&args);
    if (result < 0) return result;
    for (int i = 0; i < 256; i++)
        if (record[i] > 255) return -TR_LINUX_EIO;
    mask = field(record, 4);
    /* Require type, mode, link count, owner, group, mtime, inode and size. */
    if (mask % 32 != 31 || mask / 64 % 2 != 1 || mask / 256 % 4 != 3)
        return -TR_LINUX_EIO;
    st->links = field(record + 16, 4);
    st->uid = field(record + 20, 4);
    st->gid = field(record + 24, 4);
    st->mode = field(record + 28, 2);
    st->nsec = field(record + 120, 4);
    if (st->nsec >= 1000000000) return -TR_LINUX_EIO;
    st->major = field(record + 136, 4);
    st->minor = field(record + 140, 4);
    for (int i = 0; i < 8; i++) {
        st->inode[i] = record[32 + i];
        st->size[i] = record[40 + i];
        st->seconds[i] = record[112 + i];
    }
    return 0;
}

int tr_same_file(const struct tr_stat *a, const struct tr_stat *b)
{
    if (a->major != b->major || a->minor != b->minor) return 0;
    for (int i = 0; i < 8; i++)
        if (a->inode[i] != b->inode[i]) return 0;
    return 1;
}
