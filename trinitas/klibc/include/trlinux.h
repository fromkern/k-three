/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef TRINITAS_LINUX_H
#define TRINITAS_LINUX_H
#include <asm/unistd.h>
#include <asm/k3_directory.h>
#include <asm/k3_hwprobe.h>
#include <asm/k3_files.h>

/* Linux asm-generic/errno-base.h values used by the K3 VFS. */
#define TR_LINUX_ENOENT  2
#define TR_LINUX_EACCES 13
#define TR_LINUX_ENOTDIR 20
#define TR_LINUX_EEXIST 17
#define TR_LINUX_EISDIR 21
#define TR_LINUX_ENOTEMPTY 39
#define TR_LINUX_EXDEV 18
#define TR_LINUX_EIO 5

/* Linux UAPI selectors are numeric. Combine disjoint fields by addition. */
#define TR_AT_FDCWD (-100)
#define TR_AT_SYMLINK_NOFOLLOW 256
#define TR_AT_EMPTY_PATH 4096
#define TR_O_WRONLY 1
#define TR_O_CREAT 64
#define TR_O_NONBLOCK 2048
#define TR_O_NOFOLLOW 131072

/* The Linux statx interchange record occupies 256 octet-valued cells.
 * Keep inode and size fields at full width even on a one-word C long. */
struct tr_stat {
    unsigned char inode[8];
    unsigned char size[8];
    unsigned char seconds[8];
    unsigned long nsec;
    unsigned long major, minor, links, uid, gid, mode;
};
#define TR_DT_DIR K3_DT_DIR
#define TR_DT_REG 8
#define TR_DT_LNK 10

/* Native Linux UAPI, one T27 cell per character or scalar. */
struct tr_utsname {
    char sysname[65], nodename[65], release[65];
    char version[65], machine[65], domainname[65];
};

#define TR_LOAD_UNIT 65536UL
struct tr_sysinfo {
    long uptime;
    unsigned long loads[3];
    unsigned long totalram, freeram, sharedram, bufferram;
    unsigned long totalswap, freeswap;
    unsigned int procs;
    unsigned long totalhigh, freehigh;
    unsigned int mem_unit;
};

long tr_syscall(long number, long first, long second, long third);
long tr_getpid(void);
long tr_uname(struct tr_utsname *name);
long tr_sysinfo(struct tr_sysinfo *info);
long tr_hwprobe(struct k3_hwprobe_v1 *info);
long tr_chdir(const char *path);
long tr_getcwd(char *path, long capacity);
long tr_getdents(long descriptor, char *records, long capacity);
long tr_open(const char *path, long flags, long mode);
long tr_mkdir(const char *path, long mode);
long tr_rmdir(const char *path);
long tr_unlink(const char *path);
long tr_rename(const char *oldpath, const char *newpath);
long tr_readlink(const char *path, char *buffer, long capacity);
long tr_ftruncate(long fd, long length);
long tr_touch_now(long fd, const char *path);
long tr_stat_at(long fd, const char *path, long flags, struct tr_stat *st);
int tr_same_file(const struct tr_stat *a, const struct tr_stat *b);
long tr_open_input(void *context, const char *path);
int tr_close_input(void *context, long descriptor);
#endif
