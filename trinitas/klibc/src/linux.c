/* SPDX-License-Identifier: EUPL-1.2 */
#include "trklibc.h"
#include "trlinux.h"

_Static_assert(sizeof(struct tr_utsname) == 390, "T27 uname layout");
_Static_assert(sizeof(struct tr_sysinfo) == 14, "T27 sysinfo layout");
_Static_assert(sizeof(struct k3_hwprobe_v1) == K3_HWPROBE_V1_CELLS, "T27 hwprobe layout");

/* A Linux pointer occupies one register, including above the signed cut. */
static long read_cells(void *context, long fd, char *buffer, long count)
{
    (void)context;
    return tr_syscall(__NR_read, fd, (long)buffer, count);
}

static long write_cells(void *context, long fd, const char *buffer, long count)
{
    (void)context;
    return tr_syscall(__NR_write, fd, (long)buffer, count);
}

int tr_native_io(struct tr_io *io)
{
    if (!io) return -TR_EINVAL;
    io->context = 0;
    io->read = read_cells;
    io->write = write_cells;
    return 0;
}

long tr_getpid(void)
{
    return tr_syscall(__NR_getpid, 0, 0, 0);
}

long tr_uname(struct tr_utsname *name)
{
    return tr_syscall(__NR_uname, (long)name, 0, 0);
}

long tr_sysinfo(struct tr_sysinfo *info)
{
    return tr_syscall(__NR_sysinfo, (long)info, 0, 0);
}

long tr_hwprobe(struct k3_hwprobe_v1 *info)
{
    return tr_syscall(__NR_k3_hwprobe, (long)info, sizeof(*info), 0);
}

long tr_chdir(const char *path)
{
    return tr_syscall(__NR_chdir, (long)path, 0, 0);
}

long tr_getcwd(char *path, long capacity)
{
    return tr_syscall(__NR_getcwd, (long)path, capacity, 0);
}

long tr_getdents(long descriptor, char *records, long capacity)
{
    return tr_syscall(__NR_getdents, descriptor, (long)records, capacity);
}

long tr_open(const char *path, long flags, long mode)
{
    return tr_syscall(__NR_open, (long)path, flags, mode);
}

long tr_mkdir(const char *path, long mode)
{
    return tr_syscall(__NR_mkdir, (long)path, mode, 0);
}

long tr_unlink(const char *path)
{
    return tr_syscall(__NR_unlink, (long)path, 0, 0);
}

long tr_rmdir(const char *path)
{
    return tr_syscall(__NR_rmdir, (long)path, 0, 0);
}

long tr_rename(const char *oldpath, const char *newpath)
{
    return tr_syscall(__NR_rename, (long)oldpath, (long)newpath, 0);
}

long tr_readlink(const char *path, char *buffer, long capacity)
{
    return tr_syscall(__NR_readlink, (long)path, (long)buffer, capacity);
}

long tr_ftruncate(long fd, long length)
{
    return tr_syscall(__NR_ftruncate, fd, length, 0);
}

long tr_touch_now(long fd, const char *path)
{
    struct k3_utimensat_tail args;
    args.times = 0;
    args.flags = 0;
    return tr_syscall(__NR_utimensat, fd, (long)path, (long)&args);
}

long tr_open_input(void *context, const char *path)
{
    (void)context;
    return tr_open(path, 0, 0);
}

int tr_close_input(void *context, long descriptor)
{
    (void)context;
    return tr_syscall(__NR_close, descriptor, 0, 0);
}
