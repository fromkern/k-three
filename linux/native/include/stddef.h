/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_NATIVE_STDDEF_H
#define K3_NATIVE_STDDEF_H
#if !defined(__K3_NATIVE_T27__) || __K3_WORD_TRITS__ != 27
#error Native stddef requires the T27 compiler profile
#endif
typedef unsigned long size_t;
typedef long ptrdiff_t;
typedef int wchar_t;
#define NULL 0
#define offsetof(type, member) __builtin_offsetof(type, member)
#endif
