/* SPDX-License-Identifier: GPL-2.0-only WITH Linux-syscall-note */
#ifndef K3_NATIVE_ALIGN_H
#define K3_NATIVE_ALIGN_H
#ifndef __ASSEMBLY__
unsigned long k3_align_up(unsigned long value,unsigned long alignment);
unsigned long k3_align_down(unsigned long value,unsigned long alignment);
_Bool k3_is_aligned(unsigned long value,unsigned long alignment);
#define K3_ALIGN_INCREMENT(n,a) (((unsigned long)(a)-(unsigned long)(n)%(unsigned long)(a))%(unsigned long)(a))
#define K3_ALIGN_CONST_OK(n,a) ((unsigned long)(a)!=0 && K3_ALIGN_INCREMENT(n,a)<=7625597484986UL-(unsigned long)(n))
#define K3_ALIGN_UP(n,a) (__builtin_constant_p(n) && __builtin_constant_p(a) && K3_ALIGN_CONST_OK(n,a) ? (unsigned long)(n)+K3_ALIGN_INCREMENT(n,a) : k3_align_up(n,a))
#define K3_ALIGN_DOWN(n,a) (__builtin_constant_p(n) && __builtin_constant_p(a) && (unsigned long)(a)!=0 ? (unsigned long)(n)-(unsigned long)(n)%(unsigned long)(a) : k3_align_down(n,a))
#define K3_IS_ALIGNED(n,a) (__builtin_constant_p(n) && __builtin_constant_p(a) && (unsigned long)(a)!=0 ? (unsigned long)(n)%(unsigned long)(a)==0 : k3_is_aligned(n,a))
#endif
#endif
