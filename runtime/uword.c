/* SPDX-License-Identifier: EUPL-1.2 */
/* Native 27-trit unsigned arithmetic, represented by encoded balanced words.
 * This source is compiled by k3cc, not the host C compiler. The wrapper also
 * lets k3cc embed these definitions as separate bounded source strings.
 * The first argument lists operations that transitively need each helper.
 * It is consumed by the compiler and omitted in standalone native C. */
#if !defined(K3_UWORD_SOURCE) && !defined(__K3_NATIVE_T27__)
#error This runtime requires the native T27 profile
#endif
#ifndef K3_UWORD_SOURCE
#define K3_UWORD_SOURCE(users, ...) __VA_ARGS__
#endif

K3_UWORD_SOURCE(UWORD_MUL | UWORD_DIV,
static int __k3u_add(int a,int b){
 if(b>=0){
  if(a<=3812798742493-b)return a+b;
  return (a-3812798742493)+(b-3812798742493)-1;
 }
 if(a>=-3812798742493-b)return a+b;
 return (a+3812798742493)+(b+3812798742493)+1;
}
)
K3_UWORD_SOURCE(UWORD_MUL | UWORD_DIV,
static int __k3u_sub(int a,int b){return __k3u_add(a,-b);}
)
K3_UWORD_SOURCE(UWORD_DIV,
static int __k3u_compare(int a,int b){
 if(a<0 && b>=0)return 1;
 if(a>=0 && b<0)return -1;
 if(a<b)return -1;
 if(a>b)return 1;
 return 0;
}
)
K3_UWORD_SOURCE(UWORD_MUL | UWORD_DIV | UWORD_SHL,
static int __k3u_three(int value){
 int top=value>>26;
 return (value-(top<<26))<<1;
}
)
K3_UWORD_SOURCE(UWORD_MUL,
static int __k3u_mul(int a,int b){
 /* Balanced representatives are congruent to the unsigned inputs modulo
  * 3^27. Use trapping MUL only when the product is known to fit. The
  * symmetric range also makes negating either endpoint safe. */
 if(!a || !b)return 0;
 if(b==1)return a;
 if(b==-1)return -a;
 if(a==1)return b;
 if(a==-1)return -b;
 int left=a<0?-a:a;
 int right=b<0?-b:b;
 if((left<=1594323 && right<=1594323) ||
    (left<=729 && right<=3486784401) ||
    (right<=729 && left<=3486784401))return a*b;
 int result=0;
 while(b!=0){
  int q=b>>1;int digit=b-(q<<1);
  if(digit>0)result=__k3u_add(result,a);
  if(digit<0)result=__k3u_sub(result,a);
  b=q;
  if(b!=0)a=__k3u_three(a);
 }
 return result;
}
)
K3_UWORD_SOURCE(UWORD_SHL,
static int __k3u_shl(int value,int count){
 if(count<0 || count>=27)return 0;
 while(count>0){value=__k3u_three(value);count--;}
 return value;
}
)
K3_UWORD_SOURCE(UWORD_SHR,
static int __k3u_shr(int value,int count){
 if(count<0 || count>=27)return 0;
 while(count>0){
  int q=value>>1;int digit=value-(q<<1);
  if(digit<0)q--;
  if(value<0)q+=2541865828329;
  value=q;count--;
 }
 return value;
}
)
K3_UWORD_SOURCE(UWORD_DIV,
static int __k3u_top(int value){
 if(value>=0){if(value<2541865828329)return 0;return 1;}
 if(value< -2541865828329)return 1;
 return 2;
}
)
K3_UWORD_SOURCE(UWORD_DIV,
static int __k3u_divmod(int a,int b,int remainder){
 if(b==0)return 0;
 /* A negative encoded divisor exceeds half the radix, so the natural
  * quotient is at most one. Preserve the full radix for other cases. */
 if(b<0){
  if(a>=0 || a<b)return remainder?a:0;
  return remainder?a-b:1;
 }
 if(b==1)return remainder?0:a;
 /* The common nonnegative case needs no unsigned carries. Scale to
  * the highest useful power of three, then take one quotient trit
  * per exact downshift. Keep this private runtime self-contained. */
 if(a>=0){
  int scaled=b;
  int quotient=0;
  while(scaled<=1270932914164 && (scaled<<1)<=a)scaled=scaled<<1;
  while(1){
   quotient=quotient<<1;
   if(a>=scaled){a-=scaled;quotient++;}
   if(a>=scaled){a-=scaled;quotient++;}
   if(scaled==b)return remainder?a:quotient;
   scaled=scaled>>1;
  }
 }
 int digits[27];int i=0;
 while(i<27){
  int q=a>>1;int digit=a-(q<<1);
  if(digit<0){digit+=3;q--;}
  if(a<0)q+=2541865828329;
  digits[i]=digit;a=q;i++;
 }
 int quotient=0;int rest=0;i=26;
 while(i>=0){
  int high=__k3u_top(rest);
  rest=__k3u_add(__k3u_three(rest),digits[i]);
  quotient=__k3u_three(quotient);
  int next=0;
  while(high>0 || __k3u_compare(rest,b)>=0){
   int borrow=__k3u_compare(rest,b)<0;
   rest=__k3u_sub(rest,b);high-=borrow;next++;
  }
  quotient=__k3u_add(quotient,next);i--;
 }
 if(remainder)return rest;
 return quotient;
}
)
