/* SPDX-License-Identifier: GPL-2.0-only */
#include <asm/k3_size.h>
#define K3_SIZE_MAX 7625597484986UL
_Bool k3_size_add_checked(unsigned long a,unsigned long b,volatile unsigned long *out)
{
    _Bool overflow=a>K3_SIZE_MAX-b;*out=a+b;return overflow;
}
_Bool k3_size_sub_checked(unsigned long a,unsigned long b,volatile unsigned long *out)
{
    _Bool overflow=a<b;*out=a-b;return overflow;
}
_Bool k3_size_mul_checked(unsigned long a,unsigned long b,volatile unsigned long *out)
{
    _Bool overflow=b!=0 && a>K3_SIZE_MAX/b;*out=a*b;return overflow;
}
unsigned long size_add(unsigned long a,unsigned long b)
{
    unsigned long value;return k3_size_add_checked(a,b,&value) ? K3_SIZE_MAX : value;
}
unsigned long size_sub(unsigned long a,unsigned long b)
{
    if(a==K3_SIZE_MAX || b==K3_SIZE_MAX) return K3_SIZE_MAX;
    unsigned long value;return k3_size_sub_checked(a,b,&value) ? K3_SIZE_MAX : value;
}
unsigned long size_mul(unsigned long a,unsigned long b)
{
    unsigned long value;return k3_size_mul_checked(a,b,&value) ? K3_SIZE_MAX : value;
}
