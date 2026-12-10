/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_ASM_K3CC_H
#define K3_ASM_K3CC_H

#if !defined(__k3cc__) || !defined(__K3_NATIVE_T27__) || __K3_WORD_TRITS__ != 27
#error This compiler interface requires the native K3 T27 backend
#endif

/* Native sizeof/offsetof units are logical words. No GCC attributes, binary
 * integer widths, optimization barriers or unsupported builtins are promised.
 * Unsupported uses fail in the frontend; this is not a complete kernel compiler
 * interface. See Documentation/k3/17-native-toolchain.md in K-THREE. */
#define __compiler_offsetof(type, member) __builtin_offsetof(type, member)

#endif
