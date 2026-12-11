/* SPDX-License-Identifier: GPL-2.0-only */
#include <asm/bitops.h>
#include <asm/barrier.h>
#include <k3/atomic.h>
static unsigned long flag_word_index(unsigned long index)
{
    if(index<=3812798742493UL)return (int)index/27;
    return index/27;
}
static int flag_slot(unsigned long index)
{
    if(index<=3812798742493UL)return (int)index%27;
    return index%27;
}
static int flag_place(int slot){return 1<<slot;}
static int flag_digit(unsigned long word,int place)
{
    /* Valid 0/1-trit cells fit the positive balanced range. Fast signed
     * division is exact here; ISA SHR would round rather than floor. */
    if(word>3812798742493UL)__builtin_trap();
    int digit=((int)word/place)%3;
    if(digit>1)__builtin_trap();return digit;
}
_Bool k3_test_flag_cell(unsigned long nr,const volatile unsigned long *p)
{
    if(!p)__builtin_trap();
    unsigned long word=p[flag_word_index(nr)];int slot=flag_slot(nr),q,value;
    if(word<=3812798742493UL){q=(int)word>>slot;if((int)word-(q<<slot)<0)q--;}
    else {unsigned long shifted=word>>slot;
        if(shifted>3812798742493UL){value=shifted-((shifted>>1)<<1);if(value>1)__builtin_trap();return value!=0;}
        q=shifted;}
    int high=q>>1;value=q-(high<<1);if(value<0)value+=3;
    if(value>1)__builtin_trap();return value!=0;
}
static _Bool flag_update(unsigned long nr,volatile unsigned long *addr,int operation,int atomic)
{
    if(!addr)__builtin_trap();
    int saved=0;
    if(atomic){saved=k3t_local_irq_save();if(saved<0)__builtin_trap();}
    int place=flag_place(flag_slot(nr));
    volatile unsigned long *target=addr+flag_word_index(nr);
    unsigned long word=*target;int old=flag_digit(word,place),next=old;
    if(operation==0)next=1;else if(operation==1)next=0;else next=1-old;
    int value=(int)word;if(old)value-=place;if(next)value+=place;*target=(unsigned long)value;
    if(atomic && !k3t_local_irq_restore(saved))__builtin_trap();
    return old!=0;
}
void set_bit(unsigned long n,volatile unsigned long *p){flag_update(n,p,0,1);}
_Bool test_and_set_bit(unsigned long n,volatile unsigned long *p){return flag_update(n,p,0,1);}
void clear_bit(unsigned long n,volatile unsigned long *p){flag_update(n,p,1,1);}
_Bool test_and_clear_bit(unsigned long n,volatile unsigned long *p){return flag_update(n,p,1,1);}
void change_bit(unsigned long n,volatile unsigned long *p){flag_update(n,p,2,1);}
_Bool test_and_change_bit(unsigned long n,volatile unsigned long *p){return flag_update(n,p,2,1);}
void __set_bit(unsigned long n,volatile unsigned long *p){flag_update(n,p,0,0);}
_Bool __test_and_set_bit(unsigned long n,volatile unsigned long *p){return flag_update(n,p,0,0);}
void __clear_bit(unsigned long n,volatile unsigned long *p){flag_update(n,p,1,0);}
_Bool __test_and_clear_bit(unsigned long n,volatile unsigned long *p){return flag_update(n,p,1,0);}
void __change_bit(unsigned long n,volatile unsigned long *p){flag_update(n,p,2,0);}
_Bool __test_and_change_bit(unsigned long n,volatile unsigned long *p){return flag_update(n,p,2,0);}
_Bool test_bit(unsigned long nr,const volatile unsigned long *p)
{
    if(!p)__builtin_trap();
    return flag_digit(p[flag_word_index(nr)],flag_place(flag_slot(nr)))!=0;
}
_Bool test_bit_acquire(unsigned long nr,const volatile unsigned long *p){_Bool old=test_bit(nr,p);barrier();return old;}
void clear_bit_unlock(unsigned long nr,volatile unsigned long *p){barrier();clear_bit(nr,p);}
void __clear_bit_unlock(unsigned long nr,volatile unsigned long *p){barrier();__clear_bit(nr,p);}
_Bool test_and_set_bit_lock(unsigned long nr,volatile unsigned long *p){_Bool old=test_and_set_bit(nr,p);barrier();return old;}
unsigned long find_next_bit(const unsigned long *p,unsigned long size,unsigned long start)
{
    while(start<size){if(k3_test_flag_cell(start,p))return start;start++;}return size;
}
unsigned long find_next_zero_bit(const unsigned long *p,unsigned long size,unsigned long start)
{
    while(start<size){if(!k3_test_flag_cell(start,p))return start;start++;}return size;
}
unsigned long find_first_bit(const unsigned long *p,unsigned long size){return find_next_bit(p,size,0);}
unsigned long find_first_zero_bit(const unsigned long *p,unsigned long size){return find_next_zero_bit(p,size,0);}
unsigned long __ffs(unsigned long word){unsigned long n=find_first_bit(&word,27);if(n==27)__builtin_trap();return n;}
unsigned long ffz(unsigned long word){unsigned long n=find_first_zero_bit(&word,27);if(n==27)__builtin_trap();return n;}
unsigned long __fls(unsigned long word){unsigned long n=27;while(n){n--;if(test_bit(n,&word))return n;}__builtin_trap();return 0;}
int ffs(int word){if(!word)return 0;return __ffs((unsigned long)word)+1;}
int fls(unsigned int word){if(!word)return 0;return __fls(word)+1;}
int fls_long(unsigned long word){if(!word)return 0;return __fls(word)+1;}
unsigned long hweight_long(unsigned long word){unsigned long total=0,n=0;while(n<27){total+=test_bit(n,&word);n++;}return total;}
