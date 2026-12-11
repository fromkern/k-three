/* SPDX-License-Identifier: GPL-2.0-only */
#include <asm/k3_bitmap.h>
#define NAT_MAX 7625597484986UL
#define FLAG_MAX 3812798742493UL
/* Native SHR rounds signed balanced values; correct its remainder to floor.
 * High natural values use the explicit unsigned shift path, never narrowing. */
static unsigned long word_index(unsigned long n)
{
    if(n<=FLAG_MAX){int q=(int)n>>3;if((int)n-(q<<3)<0)q--;return q;}return n>>3;
}
static int slot_index(unsigned long n)
{
    unsigned long q=word_index(n);if(n<=FLAG_MAX)return (int)n-((int)q<<3);return n-(q<<3);
}
unsigned long k3_flags_words(unsigned long n) { return word_index(n)+(slot_index(n)!=0); }
static unsigned long byte_index(unsigned long n){if(n<=FLAG_MAX)return (int)n/8;return n/8;}
static int byte_slot(unsigned long n){if(n<=FLAG_MAX)return (int)n%8;return n%8;}
static void span(const void *p,unsigned long words)
{
    if(words && (!p || words-1>NAT_MAX-(unsigned long)p))__builtin_trap();
}
static void aliases(const void *dst,unsigned long dw,const void *src,unsigned long sw,int exact)
{
    span(dst,dw);span(src,sw);
    if(!dw || !sw || (exact && dst==src))return;
    unsigned long a=(unsigned long)dst,b=(unsigned long)src;
    if(a<=b ? b-a<dw : a-b<sw)__builtin_trap();
}
static void core_alias(const void *dst,const void *src,unsigned long n)
{
    unsigned long words=k3_flags_words(n);aliases(dst,words,src,words,1);
}
static unsigned long add(unsigned long a,unsigned long b)
{
    if(b>NAT_MAX-a)__builtin_trap();return a+b;
}
static int raw_digit(unsigned long word,int slot)
{
    int q;
    if(word<=FLAG_MAX){q=(int)word>>slot;if((int)word-(q<<slot)<0)q--;}
    else {unsigned long v=word>>slot;if(v>FLAG_MAX)return v-((v>>1)<<1);q=v;}
    int hi=q>>1,value=q-(hi<<1);if(value<0)value+=3;return value;
}
static int digit(unsigned long word,int slot)
{
    int value=raw_digit(word,slot);if(value>1)__builtin_trap();return value;
}
static int get(const unsigned long *map,unsigned long index) { return digit(map[word_index(index)],slot_index(index)); }
static void store(unsigned long *map,unsigned long index,int value,int validate)
{
    int slot=slot_index(index);unsigned long *p=map+word_index(index),place=1UL<<slot,word=*p;
    int old=raw_digit(word,slot);if(validate && old>1)__builtin_trap();
    if(old){word-=place;if(old==2)word-=place;}if(value)word+=place;*p=word;
}
static void assign(unsigned long *map,unsigned long index,int value){store(map,index,value,1);}
static void range(unsigned long start,unsigned long n)
{
    if(n && n-1>NAT_MAX-start)__builtin_trap();
}
static void clear_tail(unsigned long *map,unsigned long n)
{
    if(slot_index(n)){unsigned long result=0,word=map[word_index(n)];int place=1,i=0;
        while(i<slot_index(n)){if(digit(word,i))result+=place;place=place<<1;i++;}map[word_index(n)]=result;}
}
void bitmap_zero(unsigned long *dst,unsigned int n)
{
    unsigned long words=k3_flags_words(n),i=0;span(dst,words);while(i<words){dst[i]=0;i++;}
}
void bitmap_fill(unsigned long *dst,unsigned int n)
{
    unsigned long words=k3_flags_words(n),i=0;span(dst,words);while(i<words){dst[i]=FLAG_MAX;i++;}
}
void bitmap_copy(unsigned long *dst,const unsigned long *src,unsigned int n)
{
    core_alias(dst,src,n);unsigned long words=k3_flags_words(n),i=0;while(i<words){dst[i]=src[i];i++;}
}
void bitmap_copy_clear_tail(unsigned long *dst,const unsigned long *src,unsigned int n)
{
    bitmap_copy(dst,src,n);clear_tail(dst,n);
}
void bitmap_copy_and_extend(unsigned long *dst,const unsigned long *src,unsigned int count,unsigned int size)
{
    if(count>size)__builtin_trap();aliases(dst,k3_flags_words(size),src,k3_flags_words(count),1);
    bitmap_copy_clear_tail(dst,src,count);unsigned long i=k3_flags_words(count),end=k3_flags_words(size);while(i<end){dst[i]=0;i++;}
}
/* One word is built before writing it, supporting exact source aliases and
 * avoiding reads from an uninitialized destination. All output tails clear. */
static int logic(unsigned long *dst,const unsigned long *a,const unsigned long *b,const unsigned long *c,unsigned long n,int op)
{
    core_alias(dst,a,n);if(op!=4)core_alias(dst,b,n);if(op==5)core_alias(dst,c,n);
    unsigned long base=0;int any=0;
    while(base<n){unsigned long result=0,aw=a[word_index(base)],bw=0,cw=0;int place=1;
        if(op!=4)bw=b[word_index(base)];if(op==5)cw=c[word_index(base)];int slot=0;
        while(slot<27 && (unsigned long)slot<n-base){int x=digit(aw,slot),y=0,z=0,out;
            if(op!=4)y=digit(bw,slot);if(op==5)z=digit(cw,slot);
            if(op==0)out=x && y;else if(op==1)out=x || y;else if(op==2)out=x!=y;
            else if(op==3)out=x && !y;else if(op==4)out=!x;else out=z ? y : x;
            if(out){result+=place;any=1;}if(slot<26)place=place<<1;slot++;}
        dst[word_index(base)]=result;if(n-base<=27)break;base+=27;
    }return any;
}
_Bool bitmap_and(unsigned long *d,const unsigned long *a,const unsigned long *b,unsigned int n){return logic(d,a,b,a,n,0);}
void bitmap_or(unsigned long *d,const unsigned long *a,const unsigned long *b,unsigned int n){logic(d,a,b,a,n,1);}
void bitmap_xor(unsigned long *d,const unsigned long *a,const unsigned long *b,unsigned int n){logic(d,a,b,a,n,2);}
_Bool bitmap_andnot(unsigned long *d,const unsigned long *a,const unsigned long *b,unsigned int n){return logic(d,a,b,a,n,3);}
void bitmap_complement(unsigned long *d,const unsigned long *a,unsigned int n){logic(d,a,a,a,n,4);}
void bitmap_replace(unsigned long *d,const unsigned long *a,const unsigned long *b,const unsigned long *m,unsigned int n){logic(d,a,b,m,n,5);}
static unsigned long query(const unsigned long *a,const unsigned long *b,const unsigned long *c,unsigned long n,int op)
{
    span(a,k3_flags_words(n));if(op<6)span(b,k3_flags_words(n));if(op==5)span(c,k3_flags_words(n));
    unsigned long i=0,total=0;while(i<n){int x=get(a,i),y=0,z=0;
        if(op<6)y=get(b,i);if(op==5)z=get(c,i);
        if(op==0 && x!=y)return 0;
        if(op==1 && x && !y)return 0;
        if(op==2 && x && y)return 1;
        if(op==3)total+=x && y;
        if(op==4)total+=x && !y;
        if(op==5 && (x || y)!=z)return 0;
        if(op==6)total+=x;
        if(op==7 && x)return 0;
        if(op==8 && !x)return 0;i++;
    }if(op==2)return 0;if(op==3 || op==4 || op==6)return total;return 1;
}
_Bool bitmap_equal(const unsigned long *a,const unsigned long *b,unsigned int n){return query(a,b,a,n,0);}
_Bool bitmap_subset(const unsigned long *a,const unsigned long *b,unsigned int n){return query(a,b,a,n,1);}
_Bool bitmap_intersects(const unsigned long *a,const unsigned long *b,unsigned int n){return query(a,b,a,n,2);}
unsigned long bitmap_weight_and(const unsigned long *a,const unsigned long *b,unsigned int n){return query(a,b,a,n,3);}
unsigned long bitmap_weight_andnot(const unsigned long *a,const unsigned long *b,unsigned int n){return query(a,b,a,n,4);}
unsigned int __bitmap_weight_and(const unsigned long *a,const unsigned long *b,unsigned int n){return bitmap_weight_and(a,b,n);}
unsigned int __bitmap_weight_andnot(const unsigned long *a,const unsigned long *b,unsigned int n){return bitmap_weight_andnot(a,b,n);}
_Bool bitmap_or_equal(const unsigned long *a,const unsigned long *b,const unsigned long *c,unsigned int n){return query(a,b,c,n,5);}
unsigned int bitmap_weight(const unsigned long *a,unsigned int n){return query(a,a,a,n,6);}
_Bool bitmap_empty(const unsigned long *a,unsigned int n){return query(a,a,a,n,7);}
_Bool bitmap_full(const unsigned long *a,unsigned int n){return query(a,a,a,n,8);}
static void set_range(unsigned long *map,unsigned long start,unsigned long n,int value)
{
    range(start,n);if(n)span(map,word_index(start+n-1)+1);
    unsigned long i=0;while(i<n){assign(map,start+i,value);i++;}
}
void bitmap_set(unsigned long *map,unsigned int start,unsigned int n){set_range(map,start,n,1);}
void bitmap_clear(unsigned long *map,unsigned int start,unsigned int n){set_range(map,start,n,0);}
void __bitmap_set(unsigned long *map,unsigned int start,int len){if(len<0)__builtin_trap();bitmap_set(map,start,len);}
void __bitmap_clear(unsigned long *map,unsigned int start,int len){if(len<0)__builtin_trap();bitmap_clear(map,start,len);}
static void shift(unsigned long *dst,const unsigned long *src,unsigned long amount,unsigned long n,int left)
{
    core_alias(dst,src,n);unsigned long words=k3_flags_words(n);
    if(amount>=n){bitmap_zero(dst,n);return;}
    /* Out-of-place buffers need initialization; inplace traversal protects
     * unread source positions. Tail digits are cleared after traversal. */
    if(dst!=src)bitmap_zero(dst,n);
    unsigned long i=left ? n : 0;
    while(left ? i>0 : i<n){if(left)i--;int value=0;
        if(left ? i>=amount : amount<n-i)value=get(src,left ? i-amount : i+amount);
        if(dst==src)store(dst,i,value,0);else assign(dst,i,value);if(!left)i++;
    }if(words)clear_tail(dst,n);
}
void bitmap_shift_left(unsigned long *d,const unsigned long *s,unsigned int amount,unsigned int n){shift(d,s,amount,n,1);}
void bitmap_shift_right(unsigned long *d,const unsigned long *s,unsigned int amount,unsigned int n){shift(d,s,amount,n,0);}
void bitmap_cut(unsigned long *d,const unsigned long *s,unsigned int first,unsigned int cut,unsigned int n)
{
    /* Upstream explicitly permits partial overlap: move whole source words
     * first, then cut inplace. No scratch allocator or unread-source overwrite. */
    unsigned long words=k3_flags_words(n);span(d,words);span(s,words);
    if((unsigned long)d>(unsigned long)s){unsigned long j=words;while(j){j--;d[j]=s[j];}}
    else {unsigned long j=0;while(j<words){d[j]=s[j];j++;}}
    unsigned long i=0;while(i<n){int value=i<first ? get(d,i) : (cut<n-i ? get(d,i+cut) : 0);
        store(d,i,value,0);i++;}clear_tail(d,n);
}
unsigned long bitmap_read(const unsigned long *map,unsigned long start,unsigned long n)
{
    if(!n || n>27)return 0;range(start,n);span(map,word_index(start+n-1)+1);
    unsigned long result=0,i=0;int place=1;while(i<n){if(get(map,start+i))result+=place;if(i<26)place=place<<1;i++;}return result;
}
void bitmap_write(unsigned long *map,unsigned long value,unsigned long start,unsigned long n)
{
    if(!n || n>27)return;range(start,n);span(map,word_index(start+n-1)+1);
    unsigned long i=0;while(i<n){digit(value,i);i++;}i=0;while(i<n){assign(map,start+i,digit(value,i));i++;}
}
unsigned long bitmap_get_value8(const unsigned long *map,unsigned long start)
{
    range(start,8);span(map,word_index(start+7)+1);int i=0,weight=1,value=0;
    while(i<8){if(get(map,start+i))value+=weight;weight*=2;i++;}return value;
}
void bitmap_set_value8(unsigned long *map,unsigned long value,unsigned long start)
{
    range(start,8);span(map,word_index(start+7)+1);int i=0,v;if(value<=FLAG_MAX)v=(int)value%256;else v=value%256;
    while(i<8){assign(map,start+i,v%2);v/=2;i++;}
}
static unsigned long power2(int order)
{
    if(order<0 || order>42)__builtin_trap();unsigned long value=1;while(order){value*=2;order--;}return value;
}
unsigned long bitmap_find_next_zero_area_off(unsigned long *map,unsigned long size,unsigned long start,unsigned int nr,unsigned long mask,unsigned long offset)
{
    unsigned long alignment=add(mask,1),v=alignment;while(v>1 && v%2==0)v/=2;if(v!=1)__builtin_trap();span(map,k3_flags_words(size));
    while(1){unsigned long index=start;while(index<size && get(map,index))index++;
        if(index>size)index=size;unsigned long sum=add(index,offset),rem=sum%alignment;
        if(rem)sum=add(sum,alignment-rem);index=sum-offset;
        unsigned long end=add(index,nr);if(end>size)return end;
        unsigned long i=index;while(i<end && !get(map,i))i++;if(i==end)return index;start=i+1;
    }return size;
}
unsigned long bitmap_find_next_zero_area(unsigned long *map,unsigned long size,unsigned long start,unsigned int nr,unsigned long mask){return bitmap_find_next_zero_area_off(map,size,start,nr,mask,0);}
int bitmap_allocate_region(unsigned long *map,unsigned int pos,int order)
{
    if(order<0 || order>42)return -22;unsigned long len=power2(order),end=add(pos,len);span(map,k3_flags_words(end));
    unsigned long i=pos;while(i<end){if(get(map,i))return -16;i++;}bitmap_set(map,pos,len);return 0;
}
void bitmap_release_region(unsigned long *map,unsigned int pos,int order){bitmap_clear(map,pos,power2(order));}
int bitmap_find_free_region(unsigned long *map,unsigned int n,int order)
{
    if(order<0 || order>42)return -22;unsigned long len=power2(order),pos=0;span(map,k3_flags_words(n));
    while(pos<=n && len<=n-pos){if(pos>FLAG_MAX)return -75;if(!bitmap_allocate_region(map,pos,order))return pos;pos+=len;}return -12;
}
void bitmap_next_set_region(unsigned long *map,unsigned int *start,unsigned int *end,unsigned int size)
{
    unsigned long i=*start;if(i>size)i=size;while(i<size && !get(map,i))i++;*start=i;if(i<size)i++;while(i<size && get(map,i))i++;*end=i;
}
static void distinct(unsigned long *dst,const unsigned long *src,unsigned long n)
{
    unsigned long words=k3_flags_words(n);aliases(dst,words,src,words,0);
}
void bitmap_scatter(unsigned long *dst,const unsigned long *src,const unsigned long *mask,unsigned int n)
{
    distinct(dst,src,n);distinct(dst,mask,n);bitmap_zero(dst,n);unsigned long i=0,k=0;
    while(i<n){if(get(mask,i)){assign(dst,i,get(src,k));k++;}i++;}
}
void bitmap_gather(unsigned long *dst,const unsigned long *src,const unsigned long *mask,unsigned int n)
{
    distinct(dst,src,n);distinct(dst,mask,n);bitmap_zero(dst,n);unsigned long i=0,k=0;
    while(i<n){if(get(mask,i)){assign(dst,k,get(src,i));k++;}i++;}
}
static unsigned long remap_position(unsigned long bit,const unsigned long *old,const unsigned long *value,unsigned long n)
{
    if(bit>=n || !get(old,bit))return bit;
    unsigned long weight=bitmap_weight(value,n);if(!weight)return bit;unsigned long i=0,ordinal=0;
    while(i<(unsigned long)bit){ordinal+=get(old,i);i++;}ordinal%=weight;i=0;
    while(i<(unsigned long)n){if(get(value,i)){if(!ordinal)return i;ordinal--;}i++;}__builtin_trap();return bit;
}
int bitmap_bitremap(int bit,const unsigned long *old,const unsigned long *value,int n)
{
    if(n<0)__builtin_trap();if(bit<0)return bit;return remap_position(bit,old,value,n);
}
void bitmap_remap(unsigned long *dst,const unsigned long *src,const unsigned long *old,const unsigned long *value,unsigned int n)
{
    if(dst==src)return;distinct(dst,src,n);distinct(dst,old,n);distinct(dst,value,n);bitmap_zero(dst,n);
    unsigned long i=0;while(i<n){if(get(src,i))assign(dst,remap_position(i,old,value,n),1);i++;}
}
void bitmap_onto(unsigned long *dst,const unsigned long *src,const unsigned long *mask,unsigned int n)
{
    if(dst==src)return;distinct(dst,src,n);distinct(dst,mask,n);bitmap_zero(dst,n);unsigned long i=0,k=0;
    while(i<n){if(get(mask,i)){assign(dst,i,get(src,k));k++;}i++;}
}
void bitmap_fold(unsigned long *dst,const unsigned long *src,unsigned int size,unsigned int n)
{
    if(dst==src)return;if(!size)__builtin_trap();distinct(dst,src,n);bitmap_zero(dst,n);unsigned long i=0;
    while(i<n){if(get(src,i))assign(dst,i%size,1);i++;}
}
/* Fixed binary u32/u64 records are explicit canonical octets. Validate before
 * mutations; do not reinterpret their storage as native bitmap words. */
static void wire_import(unsigned long *map,const unsigned char *wire,unsigned long n,int cells)
{
    unsigned long records=n/(cells*8)+(n%(cells*8)!=0),wc=records*cells;
    aliases(map,k3_flags_words(n),wire,wc,0);unsigned long i=0;
    while(i<wc){if(wire[i]>255)__builtin_trap();i++;}bitmap_zero(map,n);i=0;
    while(i<n){int weight=1,slot=byte_slot(i);while(slot){weight*=2;slot--;}assign(map,i,(wire[byte_index(i)]/weight)%2);i++;}
}
static void wire_export(unsigned char *wire,const unsigned long *map,unsigned long n,int cells)
{
    unsigned long records=n/(cells*8)+(n%(cells*8)!=0),wc=records*cells;
    aliases(wire,wc,map,k3_flags_words(n),0);unsigned long i=0;
    while(i<n){get(map,i);i++;}i=0;while(i<wc){wire[i]=0;i++;}i=0;
    while(i<n){if(get(map,i)){int weight=1,slot=byte_slot(i);while(slot){weight*=2;slot--;}wire[byte_index(i)]+=weight;}i++;}
}
void bitmap_from_arr32(unsigned long *map,const __u32 *wire,unsigned int n){wire_import(map,(const unsigned char *)wire,n,4);}
void bitmap_to_arr32(__u32 *wire,const unsigned long *map,unsigned int n){wire_export((unsigned char *)wire,map,n,4);}
void bitmap_from_arr64(unsigned long *map,const __u64 *wire,unsigned int n){wire_import(map,(const unsigned char *)wire,n,8);}
void bitmap_to_arr64(__u64 *wire,const unsigned long *map,unsigned int n){wire_export((unsigned char *)wire,map,n,8);}
