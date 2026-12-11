/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_SIZE_H
#define K3_NATIVE_SIZE_H
#define __type_max(T) __builtin_k3_type_max(T)
#define __type_min(T) __builtin_k3_type_min(T)
#define type_max(t) __type_max(__typeof__(t))
#define type_min(t) __type_min(__typeof__(t))
#define K3_NATURAL_WORD(T) (__builtin_types_compatible_p(T,unsigned int) || __builtin_types_compatible_p(T,unsigned long))
_Bool k3_size_add_checked(unsigned long a,unsigned long b,volatile unsigned long *out);
_Bool k3_size_sub_checked(unsigned long a,unsigned long b,volatile unsigned long *out);
_Bool k3_size_mul_checked(unsigned long a,unsigned long b,volatile unsigned long *out);
#define K3_CHECK_SIZE(operation,a,b,d) ({ \
    _Static_assert(K3_NATURAL_WORD(__typeof__(a)) && K3_NATURAL_WORD(__typeof__(b)) && K3_NATURAL_WORD(__typeof__(*(d))),"checked size arithmetic requires native natural-word operands and storage"); \
    (void)sizeof(*(d)=*(d)); \
    operation(a,b,(volatile unsigned long *)(d)); })
#define check_add_overflow(a,b,d) K3_CHECK_SIZE(k3_size_add_checked,a,b,d)
#define check_sub_overflow(a,b,d) K3_CHECK_SIZE(k3_size_sub_checked,a,b,d)
#define check_mul_overflow(a,b,d) K3_CHECK_SIZE(k3_size_mul_checked,a,b,d)
unsigned long size_add(unsigned long a,unsigned long b);
unsigned long size_sub(unsigned long a,unsigned long b);
unsigned long size_mul(unsigned long a,unsigned long b);
#define array_size(a,b) size_mul(a,b)
#define array3_size(a,b,c) size_mul(size_mul(a,b),c)
/* Mixed/signed builtins, flexible arrays and generic wrapping operators remain
 * unsupported. No untyped fallback or binary type-width computation is used. */
#endif
