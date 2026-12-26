/* SPDX-License-Identifier: GPL-2.0-only WITH Linux-syscall-note */
#ifndef _UAPI_K3_STATFS_H
#define _UAPI_K3_STATFS_H
/* Native counters span one natural T27 word. statfs64 retains the
 * explicit eight-octet fields for counts that exceed one word. */
#define __statfs_word __kernel_ulong_t
#include <asm-generic/statfs.h>
#endif
