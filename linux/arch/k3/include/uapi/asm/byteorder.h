/* SPDX-License-Identifier: GPL-2.0-only WITH Linux-syscall-note */
#ifndef _UAPI_ASM_K3_BYTEORDER_H
#define _UAPI_ASM_K3_BYTEORDER_H

#ifdef __K3_NATIVE_T27__
/* Native words have no binary CPU byte order. These are explicit octet-field
 * codecs, not cpu_to_le/be scalar conversions or a binary bitfield ABI. */
#include <asm/k3_swab.h>
#else
#include <linux/byteorder/little_endian.h>
#endif

#endif /* _UAPI_ASM_K3_BYTEORDER_H */
