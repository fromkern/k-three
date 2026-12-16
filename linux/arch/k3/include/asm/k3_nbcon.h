/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NBCON_H
#define K3_NBCON_H
#include <asm/atomic.h>

/* UP ownership is encoded in one atomic cell. Two trits per priority,
 * followed by a Boolean trit for each unsafe state. The sole possible
 * CPU is zero. Never truncate an invalid CPU or reserved priority. */
#ifdef CONFIG_SMP
#error K3 nbcon ownership needs a CPU field for SMP
#endif
struct nbcon_state {
    unsigned int prio, req_prio;
    _Bool unsafe, unsafe_takeover;
    unsigned int cpu;
};

static inline int k3_nbcon_pack(const struct nbcon_state *s)
{
    if (s->cpu || s->prio > 3 || s->req_prio > 3)
        __builtin_trap();
    return s->prio + 9 * s->req_prio + 81 * s->unsafe + 243 * s->unsafe_takeover;
}

static inline void k3_nbcon_unpack(struct nbcon_state *s, int word)
{
    if (word < 0 || word >= 486 || word % 9 > 3 || word / 9 % 9 > 3 ||
        word / 81 % 3 > 1)
        __builtin_trap();
    s->prio = word % 9;
    s->req_prio = word / 9 % 9;
    s->unsafe = word / 81 % 3;
    s->unsafe_takeover = word / 243;
    s->cpu = 0;
}

static inline _Bool k3_nbcon_exchange(atomic_t *owner, struct nbcon_state *expected,
                                      const struct nbcon_state *next)
{
    int word = k3_nbcon_pack(expected);
    if (k3_atomic_try_cmpxchg(owner, &word, k3_nbcon_pack(next)))
        return 1;
    k3_nbcon_unpack(expected, word);
    return 0;
}
#endif
