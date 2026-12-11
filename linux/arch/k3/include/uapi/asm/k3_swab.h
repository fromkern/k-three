/* SPDX-License-Identifier: GPL-2.0-only WITH Linux-syscall-note */
#ifndef K3_NATIVE_SWAB_H
#define K3_NATIVE_SWAB_H
#include <asm/types.h>
/* External-format octets occupy native cells. Validate before writing; source
 * and destination spans may overlap. Return zero for invalid width/octet. */
int k3_swap_octets(const unsigned char *source,unsigned char *destination,int width);
void __swab16s(__u16 *value);
void __swab32s(__u32 *value);
void __swab64s(__u64 *value);
/* Value-returning aggregate ABI is not supplied by a pointer codec. */
#define __swab16(...) ({ _Static_assert(0,"binary field values require aggregate ABI or an explicit pointer codec"); 0; })
#define __swab32(...) __swab16(__VA_ARGS__)
#define __swab64(...) __swab16(__VA_ARGS__)
#define __swab16p(...) __swab16(__VA_ARGS__)
#define __swab32p(...) __swab16(__VA_ARGS__)
#define __swab64p(...) __swab16(__VA_ARGS__)
#endif
