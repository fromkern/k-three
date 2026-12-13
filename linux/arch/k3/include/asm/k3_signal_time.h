/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_SIGNAL_TIME_H
#define K3_SIGNAL_TIME_H
#include <linux/types.h>
#include <asm/k3_atomic54.h>
#include <asm/k3_hrtimer.h>

struct task_cputime_atomic {
    k3_atomic54_t utime;
    k3_atomic54_t stime;
    k3_atomic54_t sum_exec_runtime;
};

#define INIT_CPUTIME_ATOMIC (struct task_cputime_atomic) { 0 }

/* Store the full unsigned 54-trit residue in the existing balanced atomic
 * cell. Read-modify-write retries the observed value after IRQ interference.
 * As in k3_atomic54, these operations require UP and stable supervisor RAM. */
static inline __k3_u54 k3_cputime_read(const k3_atomic54_t *counter)
{
    return k3_ktime_unsigned_ns(k3_atomic54_read(counter));
}

static inline void k3_cputime_add(k3_atomic54_t *counter, __k3_u54 delta)
{
    __k3_s54 step = k3_hrtimer_from_ns(delta);
    __k3_s54 expected = k3_atomic54_read(counter);

    for (;;) {
        __k3_s54 next = k3_hrtimer_sum(expected, step, 0);
        if (k3_atomic54_try_cmpxchg(counter, &expected, next))
            return;
    }
}
#endif
