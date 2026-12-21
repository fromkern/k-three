/* SPDX-License-Identifier: EUPL-1.2 */
#include <asm/k3_math54.h>
#define CHUNK 19683
#define HALF_CHUNK 9841
#define QUOTIENT_RADIX 387420489

/* Three natural 9-trit chunks per limb. Signed SHR rounds to nearest; the
 * residual adjustment recovers floor division without an overflowing natural
 * word temporary. R is divisible by CHUNK, so a negative encoded word adds
 * R/CHUNK to the remaining quotient. All signed intermediate products fit. */
static void unpack_word(unsigned long word,int *digits)
{
    int value=(int)word,i=0;
    while(i<3) {
        int quotient=value>>9;
        int digit=value-quotient*CHUNK;
        if(digit<0) { digit+=CHUNK;quotient--; }
        if(value<0) quotient+=QUOTIENT_RADIX;
        digits[i]=digit;value=quotient;i++;
    }
}
static void unpack(const __k3_u54 *value,int *digits)
{
    unpack_word(value->low,digits);unpack_word(value->high,digits+3);
}
static unsigned long pack_word(const int *digits)
{
    int balanced[3],carry=0,i=0;
    while(i<3) {
        int digit=digits[i]+carry;carry=0;
        if(digit>HALF_CHUNK) { digit-=CHUNK;carry=1; }
        balanced[i]=digit;i++;
    }
    return (unsigned long)((balanced[2]*CHUNK+balanced[1])*CHUNK+balanced[0]);
}
static void product(const int *a,const int *b,const int *add,int *digits)
{
    int i=0;
    while(i<12) { digits[i]=0;i++; }
    i=0;
    while(i<6) {
        int j=0;
        while(j<6) { digits[i+j]+=a[i]*b[j];j++; }
        digits[i]+=add[i];i++;
    }
    int carry=0;i=0;
    while(i<12) {
        int value=digits[i]+carry;
        carry=value>>9;
        int digit=value-carry*CHUNK;
        if(digit<0) { digit+=CHUNK;carry--; }
        digits[i]=digit;i++;
    }
    if(carry) __builtin_trap();
}
static _Bool muladd_shift(const __k3_u54 *a,const __k3_u54 *b,
                       const __k3_u54 *add,unsigned long shift,__k3_u54 *out, _Bool wrap)
{
    int left[6],right[6],extra[6],digits[12],result[6];
    unpack(a,left);unpack(b,right);unpack(add,extra);
    product(left,right,extra,digits);
    if(shift>=108UL) { out->low=0;out->high=0;return 1; }
    int offset=0,bits=(int)shift;
    while(bits>=9) { bits-=9;offset++; }
    int scale=1,j=0;
    while(j<bits) { scale*=3;j++; }
    int upper_scale=CHUNK>>bits;
    int i=0;
    while(i<12-offset) {
        int value=digits[i+offset];
        int low=value>>bits;
        if(low*scale>value) low--;
        int tail=0;
        if(i+offset+1<12) {
            int next=digits[i+offset+1],quotient=next>>bits;
            if(quotient*scale>next) quotient--;
            tail=(next-quotient*scale)*upper_scale;
        }
        int digit=low+tail;
        if(i>=6) { if(digit && !wrap) return 0; }
        else result[i]=digit;
        i++;
    }
    while(i<6) { result[i]=0;i++; }
    unsigned long low=pack_word(result),high=pack_word(result+3);
    out->low=low;out->high=high;return 1;
}
_Bool k3_u54_muladd_shr(const __k3_u54 *a,const __k3_u54 *b,
                       const __k3_u54 *add,unsigned long shift,__k3_u54 *out)
{
    return muladd_shift(a,b,add,shift,out,0);
}
void k3_u54_muladd_shr_wrap(const __k3_u54 *a,const __k3_u54 *b,
                       const __k3_u54 *add,unsigned long shift,__k3_u54 *out)
{
    muladd_shift(a,b,add,shift,out,1);
}
void k3_u54_mul_wrap(const __k3_u54 *a, const __k3_u54 *b, __k3_u54 *out)
{
    int left[6], right[6], zero[6] = {0}, digits[12];
    unpack(a, left);
    unpack(b, right);
    product(left, right, zero, digits);
    out->low = pack_word(digits);
    out->high = pack_word(digits + 3);
}

_Bool k3_u54_muldiv(const __k3_u54 *a,const __k3_u54 *b,
                   const __k3_u54 *divisor,__k3_u54 *out)
{
    int left[6],right[6],zero[6],digits[12],i=0;
    unpack(a,left);unpack(b,right);
    while(i<6) { zero[i]=0;i++; }
    product(left,right,zero,digits);
    __k3_u54 high,low,remainder;
    low.low=pack_word(digits);low.high=pack_word(digits+3);
    high.low=pack_word(digits+6);high.high=pack_word(digits+9);
    return k3_u108_divmod(&high,&low,divisor,out,&remainder);
}
void k3_u54_div_round(const __k3_u54 *n,const __k3_u54 *d,
                      enum k3_div_round mode,__k3_u54 *out)
{
    if(mode<K3_DIV_DOWN || mode>K3_DIV_NEAREST) __builtin_trap();
    unsigned long dl=d->low,dh=d->high;
    __k3_u54 q,r;
    k3_u54_divmod(n,d,&q,&r);
    int increment=0;
    if(mode==K3_DIV_UP) increment=r.low!=0 || r.high!=0;
    if(mode==K3_DIV_NEAREST) {
        /* r >= d-r is equivalent to 2*r >= d without overflowing a limb. */
        unsigned long low=dl-r.low,high=dh-r.high-(dl<r.low);
        increment=r.high>high || (r.high==high && r.low>=low);
    }
    if(increment) {
        q.low++;
        if(!q.low) q.high++;
    }
    out->low=q.low;out->high=q.high;
}

int k3_s54_compare(const __k3_s54 *a, const __k3_s54 *b)
{
    if (a->high < b->high) return -1;
    if (a->high > b->high) return 1;
    if (a->low < b->low) return -1;
    return a->low > b->low;
}

/* Natural addition wraps modulo 3^27. Reinterpret its balanced residue
 * and recover the carry without ever evaluating a signed overflow. */
static int digit_sum(int a, int b, int *digit)
{
    int sum = (int)((unsigned int)a + (unsigned int)b);
    *digit = sum;
    if (a > 0 && b > 0 && sum < 0) return 1;
    if (a < 0 && b < 0 && sum > 0) return -1;
    return 0;
}

_Bool k3_s54_combine(const __k3_s54 *a, const __k3_s54 *b,
                      _Bool subtract, int trit, __k3_s54 *out)
{
    int low, high, bl = b->low, bh = b->high;
    if (trit < -1 || trit > 1) __builtin_trap();
    if (subtract) { bl = -bl; bh = -bh; }
    int carry = digit_sum(a->low, bl, &low);
    carry += digit_sum(low, trit, &low);
    int top = digit_sum(a->high, bh, &high);
    top += digit_sum(high, carry, &high);
    if (top) return 0;
    out->low = low;
    out->high = high;
    return 1;
}

_Bool k3_u54_add(const __k3_u54 *a, const __k3_u54 *b, __k3_u54 *out)
{
    unsigned int low = a->low + b->low;
    unsigned int high = a->high + b->high;
    if (high < a->high) return 0;
    if (low < a->low) {
        high++;
        if (!high) return 0;
    }
    out->low = low;
    out->high = high;
    return 1;
}
