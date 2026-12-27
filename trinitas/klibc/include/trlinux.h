/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef TRINITAS_LINUX_H
#define TRINITAS_LINUX_H
#include <asm/unistd.h>
#include <asm/k3_directory.h>
#include <asm/k3_hwprobe.h>

/* Linux asm-generic/errno-base.h values used by the K3 VFS. */
#define TR_LINUX_ENOENT  2
#define TR_LINUX_EACCES 13
#define TR_LINUX_ENOTDIR 20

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
long tr_open_input(void *context, const char *path);
int tr_close_input(void *context, long descriptor);
#endif
