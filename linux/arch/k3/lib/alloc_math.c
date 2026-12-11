/* SPDX-License-Identifier: GPL-2.0-only */
#include <asm/k3_alloc.h>
#include <asm/k3_hash.h>
_Bool k3_gfp_flag(unsigned long flags,int index)
{
    if(index<0 || index>=27)__builtin_trap();return test_bit(index,&flags);
}
int k3_gfp_zone(unsigned long flags)
{
    int dma=k3_gfp_flag(flags,0),high=k3_gfp_flag(flags,1),dma32=k3_gfp_flag(flags,2),movable=k3_gfp_flag(flags,3);
    if(dma+high+dma32>1)__builtin_trap();
    return high && movable ? 1 : 0;
}
int k3_gfp_migrate(unsigned long flags,int mobility_disabled)
{
    if(mobility_disabled)return 0;
    return k3_gfp_flag(flags,3)+2*k3_gfp_flag(flags,4);
}
int k3_page_zone_get(unsigned long flags,int position)
{
    if(position<0 || position>=27)__builtin_trap();return test_bit(position,&flags);
}
void k3_page_zone_set(volatile unsigned long *flags,int zone,int position)
{
    if(zone<0 || zone>1 || position<0 || position>=27)__builtin_trap();
    if(zone)set_bit(position,flags);else clear_bit(position,flags);
}
unsigned long k3_hash_word(unsigned long value) { return value*GOLDEN_RATIO_PRIME; }
unsigned long hash_long(unsigned long value,unsigned int trits)
{
    if(trits>27)__builtin_trap();return k3_hash_word(value)>>(27-trits);
}
unsigned long hash_ptr(const void *pointer,unsigned int trits) { return hash_long((unsigned long)pointer,trits); }
