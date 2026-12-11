/* SPDX-License-Identifier: GPL-2.0-only */
#include <asm/k3_swab.h>
int k3_swap_octets(const unsigned char *source,unsigned char *destination,int width)
{
    if(width!=2 && width!=4 && width!=8) return 0;
    unsigned char copy[8];int i=0;
    while(i<width) { unsigned char value=source[i];if(value>255) return 0;copy[i]=value;i++; }
    i=0;while(i<width) { destination[i]=copy[width-1-i];i++; }return 1;
}
void __swab16s(__u16 *value) { if(!k3_swap_octets(value->octets,value->octets,2)) __builtin_trap(); }
void __swab32s(__u32 *value) { if(!k3_swap_octets(value->octets,value->octets,4)) __builtin_trap(); }
void __swab64s(__u64 *value) { if(!k3_swap_octets(value->octets,value->octets,8)) __builtin_trap(); }
