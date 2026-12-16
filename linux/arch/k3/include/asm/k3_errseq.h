/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_ERRSEQ_H
#define K3_ERRSEQ_H
/* Eight natural trits for errno, one Boolean seen trit and eighteen
 * generation trits. Update the entire cell through Linux's cmpxchg loop.
 * The natural residue of a negative register still has the same low
 * digits because both field boundaries divide 3^27. */
#define K3_ERRSEQ_SEEN 6561UL
#define K3_ERRSEQ_STEP 19683UL

static inline bool k3_errseq_seen(unsigned long value)
{
    return value % K3_ERRSEQ_STEP >= K3_ERRSEQ_SEEN;
}

static inline unsigned long k3_errseq_replace(unsigned long old, int error)
{
    unsigned long generation = old - old % K3_ERRSEQ_STEP;
    return generation + (k3_errseq_seen(old) ? K3_ERRSEQ_STEP : 0) + (unsigned long)-error;
}

static inline int k3_errseq_error(unsigned long value)
{
    return -(int)(value % K3_ERRSEQ_SEEN);
}
#endif
