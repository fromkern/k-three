/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _ASM_K3_RESOURCE_H
#define _ASM_K3_RESOURCE_H
#ifdef __K3_NATIVE_T27__
#define RLIM_INFINITY 7625597484986UL
#include <uapi/asm-generic/resource.h>
#else
#define RLIMIT_CPU 0
#define RLIMIT_FSIZE 1
#define RLIMIT_DATA 2
#define RLIMIT_STACK 3
#define RLIMIT_CORE 4
#define RLIMIT_RSS 5
#define RLIMIT_NPROC 6
#define RLIMIT_NOFILE 7
#define RLIMIT_MEMLOCK 8
#define RLIMIT_AS 9
#endif
#endif
