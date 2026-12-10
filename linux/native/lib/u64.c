/* SPDX-License-Identifier: GPL-2.0-only */
/* Explicit binary64 protocol arithmetic on native T27 code and u32 helpers.
 * No native C unsigned-long-long/GNU ABI claim. All intermediates fit a word.
 */
#include <k3/u64.h>

k3_word k3t_u64_limbs(k3_word low, k3_word high) {
    return low>=0 && low<=4294967295 && high>=0 && high<=4294967295;
}
k3_word k3t_u64_output(k3_word *out, k3_word displacement) {
    k3_addr end=0;
    return out!=0 && k3t_addr_add(out,displacement,&end)!=0;
}
k3_word k3t_u64_pair(k3_word low, k3_word high, k3_word *out) {
    if (k3t_u64_limbs(low,high)==0 || k3t_u64_output(out,1)==0) return 0;
    k3_addr next=0; k3t_addr_add(out,1,&next);
    k3_word *upper=next;
    *out=low; *upper=high;
    return 1;
}
k3_word k3t_u64_quad(k3_word ql,k3_word qh,k3_word rl,k3_word rh,k3_word *out) {
    if (k3t_u64_output(out,3)==0) return 0;
    k3_addr next=0; k3t_addr_add(out,2,&next);
    if (k3t_u64_pair(ql,qh,out)==0) return 0;
    return k3t_u64_pair(rl,rh,next);
}
k3_word k3t_u64_add(k3_word al,k3_word ah,k3_word bl,k3_word bh,k3_word *out) {
    if (k3t_u64_limbs(al,ah)==0 || k3t_u64_limbs(bl,bh)==0) return 0;
    k3_word low=al+bl; k3_word high=ah+bh;
    if (low>=4294967296) { low-=4294967296; high+=1; }
    if (high>=4294967296) high-=4294967296;
    return k3t_u64_pair(low,high,out);
}
k3_word k3t_u64_sub(k3_word al,k3_word ah,k3_word bl,k3_word bh,k3_word *out) {
    if (k3t_u64_limbs(al,ah)==0 || k3t_u64_limbs(bl,bh)==0) return 0;
    k3_word low=al-bl; k3_word high=ah-bh;
    if (low<0) { low+=4294967296; high-=1; }
    if (high<0) high+=4294967296;
    return k3t_u64_pair(low,high,out);
}
k3_word k3t_u64_and(k3_word al,k3_word ah,k3_word bl,k3_word bh,k3_word *out) {
    if (k3t_u64_limbs(al,ah)==0 || k3t_u64_limbs(bl,bh)==0) return 0;
    return k3t_u64_pair(__builtin_k3_u32_and(al,bl),__builtin_k3_u32_and(ah,bh),out);
}
k3_word k3t_u64_or(k3_word al,k3_word ah,k3_word bl,k3_word bh,k3_word *out) {
    if (k3t_u64_limbs(al,ah)==0 || k3t_u64_limbs(bl,bh)==0) return 0;
    return k3t_u64_pair(__builtin_k3_u32_or(al,bl),__builtin_k3_u32_or(ah,bh),out);
}
k3_word k3t_u64_xor(k3_word al,k3_word ah,k3_word bl,k3_word bh,k3_word *out) {
    if (k3t_u64_limbs(al,ah)==0 || k3t_u64_limbs(bl,bh)==0) return 0;
    return k3t_u64_pair(__builtin_k3_u32_xor(al,bl),__builtin_k3_u32_xor(ah,bh),out);
}
k3_word k3t_u64_not(k3_word low,k3_word high,k3_word *out) {
    if (k3t_u64_limbs(low,high)==0) return 0;
    return k3t_u64_pair(__builtin_k3_u32_not(low),__builtin_k3_u32_not(high),out);
}
k3_word k3t_u64_shl(k3_word low,k3_word high,k3_word count,k3_word *out) {
    if (k3t_u64_limbs(low,high)==0) return 0;
    if (count<0 || count>=64) return k3t_u64_pair(0,0,out);
    if (count==0) return k3t_u64_pair(low,high,out);
    if (count>=32) return k3t_u64_pair(0,__builtin_k3_u32_shl(low,count-32),out);
    return k3t_u64_pair(__builtin_k3_u32_shl(low,count),
        __builtin_k3_u32_or(__builtin_k3_u32_shl(high,count),__builtin_k3_u32_shr(low,32-count)),out);
}
k3_word k3t_u64_shr(k3_word low,k3_word high,k3_word count,k3_word *out) {
    if (k3t_u64_limbs(low,high)==0) return 0;
    if (count<0 || count>=64) return k3t_u64_pair(0,0,out);
    if (count==0) return k3t_u64_pair(low,high,out);
    if (count>=32) return k3t_u64_pair(__builtin_k3_u32_shr(high,count-32),0,out);
    return k3t_u64_pair(
        __builtin_k3_u32_or(__builtin_k3_u32_shr(low,count),__builtin_k3_u32_shl(high,32-count)),
        __builtin_k3_u32_shr(high,count),out);
}
k3_word k3t_u64_compare(k3_word al,k3_word ah,k3_word bl,k3_word bh,k3_word *out) {
    if (out==0 || k3t_u64_limbs(al,ah)==0 || k3t_u64_limbs(bl,bh)==0) return 0;
    if (ah<bh || (ah==bh && al<bl)) *out=-1;
    else if (ah>bh || (ah==bh && al>bl)) *out=1;
    else *out=0;
    return 1;
}
k3_word k3t_u64_mul(k3_word al,k3_word ah,k3_word bl,k3_word bh,k3_word *out) {
    if (k3t_u64_limbs(al,ah)==0 || k3t_u64_limbs(bl,bh)==0) return 0;
    k3_word a0=__builtin_k3_u32_and(al,65535); k3_word a1=__builtin_k3_u32_shr(al,16);
    k3_word b0=__builtin_k3_u32_and(bl,65535); k3_word b1=__builtin_k3_u32_shr(bl,16);
    k3_word product=a0*b0;
    k3_word cross=a0*b1+a1*b0+__builtin_k3_u32_shr(product,16);
    k3_word carry=0;
    /* The cross sum has 33 bits. Normalize before calling a u32 helper. */
    if (cross>=4294967296) { cross-=4294967296; carry=65536; }
    k3_word low=__builtin_k3_u32_or(__builtin_k3_u32_and(product,65535),
        __builtin_k3_u32_shl(__builtin_k3_u32_and(cross,65535),16));
    k3_word high=a1*b1+__builtin_k3_u32_shr(cross,16)+carry;
    high=__builtin_k3_u32_add(high,__builtin_k3_u32_mul(ah,bl));
    high=__builtin_k3_u32_add(high,__builtin_k3_u32_mul(al,bh));
    return k3t_u64_pair(low,high,out);
}
k3_word k3t_u64_divmod(k3_word al,k3_word ah,k3_word bl,k3_word bh,k3_word *out) {
    if (k3t_u64_limbs(al,ah)==0 || k3t_u64_limbs(bl,bh)==0 || k3t_u64_output(out,3)==0) return 0;
    if (bl==0 && bh==0) return k3t_u64_quad(0,0,al,ah,out);
    if (ah<bh || (ah==bh && al<bl)) return k3t_u64_quad(0,0,al,ah,out);
    k3_word ql=0; k3_word qh=0; k3_word rl=al; k3_word rh=ah;
    k3_word cl=bl; k3_word ch=bh; k3_word bit=0;
    /* Align the denominator to the numerator, then subtract downwards. The
     * guard prevents a 65th-bit intermediate; typical large denominators need
     * only a few rounds rather than an unconditional 64-bit scan. */
    while (ch<2147483648) {
        k3_word nh=__builtin_k3_u32_or(__builtin_k3_u32_shl(ch,1),__builtin_k3_u32_shr(cl,31));
        k3_word nl=__builtin_k3_u32_shl(cl,1);
        if (nh>ah || (nh==ah && nl>al)) break;
        cl=nl; ch=nh; bit++;
    }
    while (bit>=0) {
        if (rh>ch || (rh==ch && rl>=cl)) {
            k3_word borrow=0;
            if (rl<cl) { rl=rl+4294967296-cl; borrow=1; }
            else rl-=cl;
            rh=rh-ch-borrow;
            if (rh<0) rh+=4294967296;
            if (bit>=32) qh=__builtin_k3_u32_or(qh,__builtin_k3_u32_shl(1,bit-32));
            else ql=__builtin_k3_u32_or(ql,__builtin_k3_u32_shl(1,bit));
        }
        if (bit>0) {
            cl=__builtin_k3_u32_or(__builtin_k3_u32_shr(cl,1),__builtin_k3_u32_shl(ch,31));
            ch=__builtin_k3_u32_shr(ch,1);
        }
        bit--;
    }
    return k3t_u64_quad(ql,qh,rl,rh,out);
}
k3_word k3t_u64_load_octets(k3_addr source,k3_word endian,k3_word *out) {
    k3_addr last=0;
    if ((endian!=0 && endian!=1) || k3t_u64_output(out,1)==0 || k3t_addr_add(source,7,&last)==0) return 0;
    k3_word low=0; k3_word high=0; k3_word i;
    for (i=0;i<8;i++) {
        k3_word index=i;
        if (endian==0) index=7-i;
        k3_addr address=0; k3t_addr_add(source,index,&address);
        k3_word *cell=address;
        if (*cell<0 || *cell>255) return 0;
        if (i<4) high=high*256+*cell;
        else low=low*256+*cell;
    }
    return k3t_u64_pair(low,high,out);
}
k3_word k3t_u64_store_octets(k3_word low,k3_word high,k3_addr destination,k3_word endian) {
    k3_addr last=0;
    if ((endian!=0 && endian!=1) || k3t_u64_limbs(low,high)==0 || k3t_addr_add(destination,7,&last)==0) return 0;
    k3_word i;
    for (i=0;i<8;i++) {
        k3_word part=low; k3_word shift=i*8;
        if (i>=4) { part=high; shift=(i-4)*8; }
        k3_word octet=__builtin_k3_u32_and(__builtin_k3_u32_shr(part,shift),255);
        k3_word index=i;
        if (endian==1) index=7-i;
        k3_addr address=0; k3t_addr_add(destination,index,&address);
        k3_word *cell=address; *cell=octet;
    }
    return 1;
}
