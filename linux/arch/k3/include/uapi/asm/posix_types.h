/* SPDX-License-Identifier: GPL-2.0-only WITH Linux-syscall-note */
#ifndef _UAPI_K3_POSIX_TYPES_H
#define _UAPI_K3_POSIX_TYPES_H
#include <asm/types.h>
#ifndef __ASSEMBLY__
/* Native identifiers, counts and offsets. No binary long/size_t substitution. */
typedef long __kernel_long_t;
typedef unsigned long __kernel_ulong_t;
typedef unsigned long __kernel_ino_t;
typedef unsigned int __kernel_mode_t;
typedef int __kernel_pid_t;
typedef int __kernel_ipc_pid_t;
typedef unsigned int __kernel_uid_t;
typedef unsigned int __kernel_gid_t;
typedef long __kernel_suseconds_t;
typedef int __kernel_daddr_t;
typedef unsigned int __kernel_uid32_t;
typedef unsigned int __kernel_gid32_t;
typedef unsigned int __kernel_old_uid_t;
typedef unsigned int __kernel_old_gid_t;
typedef unsigned int __kernel_old_dev_t;
typedef unsigned long __kernel_size_t;
typedef long __kernel_ssize_t;
typedef long __kernel_ptrdiff_t;
typedef struct { int val[2]; } __kernel_fsid_t;
typedef long __kernel_off_t;
/* Future large native values have 54 trits, as two radix-3^27 limbs. Layout
 * only: aggregate arithmetic/calling conventions are not implemented yet. */
typedef __k3_s54 __kernel_loff_t;
typedef __k3_s54 __kernel_time64_t;
typedef long __kernel_old_time_t;
typedef long __kernel_time_t;
typedef long __kernel_clock_t;
typedef int __kernel_timer_t;
typedef int __kernel_clockid_t;
typedef char *__kernel_caddr_t;
/* Legacy narrow IDs are binary interoperability fields. */
typedef __u16 __kernel_uid16_t;
typedef __u16 __kernel_gid16_t;
#endif
#endif
