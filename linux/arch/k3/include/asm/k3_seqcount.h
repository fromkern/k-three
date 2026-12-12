/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_SEQCOUNT_H
#define K3_SEQCOUNT_H
/* Writers own the counter under the upstream serialization rules. A
 * natural T27 word has odd modulus. Reserve its final even residue so
 * the last active writer returns to zero, preserving reader parity. */
#define K3_SEQ_MODULUS 7625597484986U
static inline unsigned int k3_seq_next(unsigned int n)
{
    return n == K3_SEQ_MODULUS - 1U ? 0U : n + 1U;
}
static inline unsigned int k3_seq_even(unsigned int n)
{
    return n - n % 2U;
}
#define seqcount_index(n) ((unsigned int)(n) % 2U)
#define __seq_step(n) ((n) = k3_seq_next(n))
#define __seq_skip(n) ((n) = k3_seq_next(k3_seq_next(n)))
#define __seq_even(n) k3_seq_even(n)
#endif
