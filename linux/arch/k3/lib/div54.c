/* SPDX-License-Identifier: GPL-2.0-only */
#include <asm/k3_div54.h>
#define THIRD 2541865828329UL
#define TWO_THIRDS 5083731656658UL
#define MAX_SIGNED 3812798742493
#define SHIFT_LIMIT 1270932914164
_Static_assert(MAX_SIGNED / 3 == SHIFT_LIMIT, "native shift bound");
_Static_assert((MAX_SIGNED - 1) / 3 == SHIFT_LIMIT, "native shift bound digit one");
_Static_assert((MAX_SIGNED - 2) / 3 == SHIFT_LIMIT - 1, "native shift bound digit two");

/* Shift one natural limb by one trit without a double-width temporary or
 * overflowing signed multiplication. Return the discarded natural trit. */
static int shift_limb(unsigned long *word, int digit)
{
    if (digit < 0 || digit > 2) __builtin_trap();
    unsigned long value = *word;
    int carry = 0;
    if (value >= TWO_THIRDS) { value -= TWO_THIRDS; carry = 2; }
    else if (value >= THIRD) { value -= THIRD; carry = 1; }
    int tail = (int)value;
    /* MAX_SIGNED = 3*SHIFT_LIMIT + 1. Each incoming digit is 0..2,
     * so only digit 2 lowers floor((MAX_SIGNED-digit)/3). Computing a full
     * native long division here repeated it five times per quotient trit. */
    int limit = SHIFT_LIMIT;
    if (digit == 2) limit--;
    if (tail > limit) tail -= (int)THIRD;
    /* Form the negative result without an out-of-range intermediate product. */
    if (tail < 0) *word = (unsigned long)((tail + 1) * 3 - (3 - digit));
    else *word = (unsigned long)(tail * 3 + digit);
    return carry;
}

_Bool k3_u108_divmod(const __k3_u54 *high,const __k3_u54 *n,
                    const __k3_u54 *d,__k3_u54 *q,__k3_u54 *r)
{
    unsigned long nl = n->low, nh = n->high;
    unsigned long dl = d->low, dh = d->high;
    unsigned long ql = 0, qh = 0, rl = high->low, rh = high->high;
    if (!dl && !dh) __builtin_trap();
    if (rh > dh || (rh == dh && rl >= dl)) return 0;
    int i = 0;
    while (i < 54) {
        int digit;
        if (i < 27) digit = shift_limb(&nh, 0);
        else digit = shift_limb(&nl, 0);
        int carry = shift_limb(&rl, digit);
        int top = shift_limb(&rh, carry);
        int quotient = 0;
        /* Previous remainder < divisor, so each quotient trit is 0..2. */
        while (top || rh > dh || (rh == dh && rl >= dl)) {
            int borrow = rl < dl;
            rl -= dl;
            int high_borrow = rh < dh || (borrow && rh == dh);
            rh = rh - dh - borrow;
            top -= high_borrow;
            quotient++;
            if (quotient > 2 || top < 0) __builtin_trap();
        }
        carry = shift_limb(&ql, quotient);
        if (shift_limb(&qh, carry)) __builtin_trap();
        i++;
    }
    q->low = ql; q->high = qh;
    r->low = rl; r->high = rh;return 1;
}
void k3_u54_divmod(const __k3_u54 *n,const __k3_u54 *d,
                  __k3_u54 *q,__k3_u54 *r)
{
    __k3_u54 high;high.low=0;high.high=0;
    if(!k3_u108_divmod(&high,n,d,q,r)) __builtin_trap();
}

int k3_s54_magnitude(const __k3_s54 *in, __k3_u54 *out)
{
    int low = in->low, high = in->high;
    int negative = high < 0 || (high == 0 && low < 0);
    if (negative) { low = -low; high = -high; }
    if (low < 0) high--;
    out->low = (unsigned long)low; out->high = (unsigned long)high;
    return negative;
}
void k3_s54_from_magnitude(const __k3_u54 *in, int negative, __k3_s54 *out)
{
    int low = (int)in->low, high = (int)in->high;
    if (high < 0 || (high == MAX_SIGNED && low < 0)) __builtin_trap();
    if (low < 0) high++;
    if (negative) { low = -low; high = -high; }
    out->low = low; out->high = high;
}
void k3_s54_divmod(const __k3_s54 *n, const __k3_s54 *d,
                  __k3_s54 *q, __k3_s54 *r)
{
    __k3_u54 numerator, divisor, quotient, remainder;
    int ns = k3_s54_magnitude(n, &numerator), ds = k3_s54_magnitude(d, &divisor);
    k3_u54_divmod(&numerator, &divisor, &quotient, &remainder);
    k3_s54_from_magnitude(&quotient, ns != ds, q);
    k3_s54_from_magnitude(&remainder, ns, r);
}
unsigned long k3_u54_div_word(__k3_u54 *n, unsigned long divisor)
{
    __k3_u54 d, q, r;
    d.low = divisor; d.high = 0;
    k3_u54_divmod(n, &d, &q, &r);
    n->low = q.low; n->high = q.high;
    return r.low;
}
