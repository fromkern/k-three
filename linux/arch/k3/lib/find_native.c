/* SPDX-License-Identifier: GPL-2.0-only */
#include <asm/k3_find.h>
static int match(const unsigned long *a,const unsigned long *b,const unsigned long *c,int mode,unsigned long index)
{
    int first=k3_test_flag_cell(index,a);
    if(mode==0)return first && k3_test_flag_cell(index,b);
    if(mode==1)return first && !k3_test_flag_cell(index,b);
    if(mode==2)return first || k3_test_flag_cell(index,b);
    if(mode==3)return first && k3_test_flag_cell(index,b) && k3_test_flag_cell(index,c);
    return first && k3_test_flag_cell(index,b) && !k3_test_flag_cell(index,c);
}
static unsigned long scan(const unsigned long *a,const unsigned long *b,const unsigned long *c,unsigned long size,unsigned long start,unsigned long nth,int mode)
{
    while(start<size){if(match(a,b,c,mode,start)){if(!nth)return start;nth--;}start++;}return size;
}
unsigned long find_next_and_bit(const unsigned long *a,const unsigned long *b,unsigned long size,unsigned long start){return scan(a,b,a,size,start,0,0);}
unsigned long find_next_andnot_bit(const unsigned long *a,const unsigned long *b,unsigned long size,unsigned long start){return scan(a,b,a,size,start,0,1);}
unsigned long find_next_or_bit(const unsigned long *a,const unsigned long *b,unsigned long size,unsigned long start){return scan(a,b,a,size,start,0,2);}
unsigned long find_first_and_bit(const unsigned long *a,const unsigned long *b,unsigned long size){return scan(a,b,a,size,0,0,0);}
unsigned long find_first_andnot_bit(const unsigned long *a,const unsigned long *b,unsigned long size){return scan(a,b,a,size,0,0,1);}
unsigned long find_first_and_and_bit(const unsigned long *a,const unsigned long *b,const unsigned long *c,unsigned long size){return scan(a,b,c,size,0,0,3);}
unsigned long find_nth_bit(const unsigned long *a,unsigned long size,unsigned long nth){return scan(a,a,a,size,0,nth,0);}
unsigned long find_nth_and_bit(const unsigned long *a,const unsigned long *b,unsigned long size,unsigned long nth){return scan(a,b,a,size,0,nth,0);}
unsigned long find_nth_and_andnot_bit(const unsigned long *a,const unsigned long *b,const unsigned long *c,unsigned long size,unsigned long nth){return scan(a,b,c,size,0,nth,4);}
unsigned long find_last_bit(const unsigned long *a,unsigned long size){unsigned long n=size;while(n){n--;if(k3_test_flag_cell(n,a))return n;}return size;}
static unsigned long wire_scan(const unsigned char *a,unsigned long size,unsigned long start,int want)
{
    while(start<size){unsigned long byte=a[start/8];if(byte>255)__builtin_trap();
        int slot=start%8,weight=1;while(slot){weight*=2;slot--;}
        if(((int)byte/weight)%2==want)return start;start++;}return size;
}
unsigned long find_next_bit_le(const void *a,unsigned long size,unsigned long start){return wire_scan(a,size,start,1);}
unsigned long find_next_zero_bit_le(const void *a,unsigned long size,unsigned long start){return wire_scan(a,size,start,0);}
unsigned long find_first_zero_bit_le(const void *a,unsigned long size){return wire_scan(a,size,0,0);}
