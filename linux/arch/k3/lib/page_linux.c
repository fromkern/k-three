/* SPDX-License-Identifier: GPL-2.0-only */
#include <asm/page.h>
#include <asm/k3_align.h>
unsigned long k3_page_align(unsigned long address)
{
    unsigned long tail=address%729UL;
    if (!tail) return address;
    unsigned long increment=729UL-tail;
    if (increment>7625597484986UL-address) __builtin_trap();
    return address+increment;
}
int k3_get_order(unsigned long words)
{
    if (!words) __builtin_trap();
    unsigned long pages=(words-1)/729UL+1;
    unsigned long capacity=1; int order=0;
    while (capacity<pages) { capacity*=3UL; order++; }
    return order;
}
unsigned long k3_pfn_up(unsigned long address)
{
    return address/729UL+(address%729UL!=0);
}
unsigned long k3_pfn_phys(unsigned long pfn)
{
    if(pfn>=10460353203UL) __builtin_trap(); return pfn*729UL;
}
unsigned long k3_align_up(unsigned long value,unsigned long alignment)
{
    if(!alignment) __builtin_trap();
    unsigned long tail=value%alignment;
    if(!tail) return value;
    unsigned long delta=alignment-tail;
    if(delta>7625597484986UL-value) __builtin_trap();
    return value+delta;
}
unsigned long k3_align_down(unsigned long value,unsigned long alignment)
{
    if(!alignment) __builtin_trap(); return value-value%alignment;
}
_Bool k3_is_aligned(unsigned long value,unsigned long alignment)
{
    if(!alignment) __builtin_trap(); return value%alignment==0;
}
