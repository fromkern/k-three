/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_TYPES_H
#define K3_NATIVE_TYPES_H
#if !defined(__K3_NATIVE_T27__) || __K3_NATIVE_T27__ != 1
#error This header requires the native T27 compiler profile
#endif
#define K3_NATIVE_WORD_TRITS 27
#define K3_NATIVE_TRYTE_TRITS 9
#define K3_NATIVE_WORD_MAX 3812798742493
#define K3_NATIVE_WORD_MIN (-3812798742493)
/* Native balanced values and encoded word addresses, not binary u32/u64. */
typedef int k3_word;
typedef int k3_sword;
typedef int k3_addr;
#endif
