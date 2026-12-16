/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_MUTEX_OWNER_H
#define K3_MUTEX_OWNER_H
#include <asm/k3_atomic54.h>
#include <asm/k3_task_flags.h>
#include <asm/barrier.h>

/* No alignment bits are available in a T27 pointer. Use the existing
 * UP atomic pair for the owner cell and three independent flag trits.
 * The limbs are compared for equality only, never added as a number. */
static inline __k3_s54 k3_mutex_pair(unsigned long owner, unsigned long flags)
{
    __k3_s54 result = { (long)owner, (long)flags };
    return result;
}

static inline bool k3_mutex_acquire(k3_atomic54_t *cell, __k3_s54 *old,
                                    __k3_s54 next)
{
    if (!k3_atomic54_try_cmpxchg(cell, old, next))
        return false;
    barrier();
    return true;
}

static inline bool k3_mutex_release(k3_atomic54_t *cell, __k3_s54 *old,
                                    __k3_s54 next)
{
    barrier();
    return k3_atomic54_try_cmpxchg(cell, old, next);
}

static inline void k3_mutex_flags(k3_atomic54_t *cell, unsigned long mask, bool set)
{
    __k3_s54 old = k3_atomic54_read(cell), next;
    do {
        next = old;
        if (set)
            next.high |= mask;
        else
            next.high = k3_flags_word_clear(old.high, mask);
    } while (!k3_atomic54_try_cmpxchg(cell, &old, next));
}
#endif
