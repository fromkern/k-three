/* SPDX-License-Identifier: GPL-2.0-only WITH Linux-syscall-note */
#ifndef _UAPI_K3_TYPES_H
#define _UAPI_K3_TYPES_H

#if !defined(__K3_NATIVE_T27__) || __K3_NATIVE_T27__ != 1
#error K3 types require the native T27 compiler profile
#endif

#ifndef __ASSEMBLY__
/* Native arithmetic types. Sizes and addresses are measured in word cells. */
typedef signed char __k3_s9;
typedef unsigned char __k3_u9;
typedef short __k3_s18;
typedef unsigned short __k3_u18;
typedef int __k3_s27;
typedef unsigned int __k3_u27;
/* Aggregate native 54-trit storage, radix-3^27 low/high limbs. */
typedef struct { int low; int high; } __k3_s54;
typedef struct { unsigned int low; unsigned int high; } __k3_u54;

/* Fixed binary fields at Linux interoperability boundaries. Each element is
 * an octet value stored in one native cell, in external least-significant-first
 * order. Signed fields contain external two's-complement octets. These are
 * aggregates, deliberately not aliases of native arithmetic scalars. Code must
 * validate octets and use explicit codecs before doing arithmetic. They do not
 * define native integer widths, byte order, packing, alignment or a module ABI.
 */
typedef struct { unsigned char octets[1]; } __u8;
typedef struct { unsigned char octets[1]; } __s8;
typedef struct { unsigned char octets[2]; } __u16;
typedef struct { unsigned char octets[2]; } __s16;
typedef struct { unsigned char octets[4]; } __u32;
typedef struct { unsigned char octets[4]; } __s32;
typedef struct { unsigned char octets[8]; } __u64;
typedef struct { unsigned char octets[8]; } __s64;
#endif
#endif
