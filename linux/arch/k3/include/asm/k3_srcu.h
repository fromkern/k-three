/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_TINY_SRCU_H
#define K3_TINY_SRCU_H
/* Four phases per reader-bank cycle. Use the largest complete cycle
 * in a natural T27 word. The completed sentinel (1) is never a cookie. */
#define K3_SRCU_PERIOD 7625597484984UL
static inline unsigned long k3_srcu_advance(unsigned long phase)
{
    return phase == K3_SRCU_PERIOD - 1 ? 0 : phase + 1;
}
static inline int k3_srcu_bank(unsigned long phase)
{
    unsigned int pos = phase % 4;
    return pos == 1 || pos == 2;
}
static inline unsigned long k3_srcu_cookie(unsigned long phase)
{
    unsigned long next = phase + 2 + phase % 2;
    return next >= K3_SRCU_PERIOD ? next - K3_SRCU_PERIOD : next;
}
static inline unsigned long k3_srcu_distance(unsigned long a, unsigned long b)
{
    return b >= a ? b - a : K3_SRCU_PERIOD - a + b;
}
static inline _Bool k3_srcu_before(unsigned long a, unsigned long b)
{
    unsigned long d = k3_srcu_distance(a,b);
    return d != 0 && d <= K3_SRCU_PERIOD / 2;
}
#endif
