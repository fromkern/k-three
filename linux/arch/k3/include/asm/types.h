/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _K3_KERNEL_TYPES_H
#define _K3_KERNEL_TYPES_H
#include <uapi/asm/types.h>
#ifndef __ASSEMBLY__
/* These aliases retain the explicit binary-field aggregates. Kernel arithmetic
 * must use native __k3_s27/__k3_u27 types, or checked format codecs. */
typedef __s8 s8;
typedef __u8 u8;
typedef __s16 s16;
typedef __u16 u16;
typedef __s32 s32;
typedef __u32 u32;
typedef __s64 s64;
typedef __u64 u64;
#endif
#endif
