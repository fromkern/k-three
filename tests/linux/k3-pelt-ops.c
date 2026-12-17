// SPDX-License-Identifier: EUPL-1.2
#include "../../../kernel/sched/pelt.h"

int k3_pelt_ops(void);
int k3_pelt_ops(void)
{
    static struct rq rq;
    rq_u64_t now = { 1023, 0 };
    struct sched_avg *avg = &rq.avg_rt;

    if (update_rt_rq_load_avg(now, &rq, 1) || avg->last_update_time.low)
        return 1;
    now.low = 32UL * 1024 * 1024 + 17;
    if (!update_rt_rq_load_avg(now, &rq, 1))
        return 2;
    /* d(1024) + 47742 - d(47742) - 1024, with
     * d(x) = floor(floor(x/2) * 4294967295 / 4294967296). */
    if (avg->period_contrib || avg->last_update_time.low != now.low - 17 ||
        avg->load_sum.high || avg->load_sum.low != 23359 ||
        avg->runnable_sum.high || avg->runnable_sum.low != 1379325591 ||
        avg->util_sum != 1379325591 || avg->util_avg != 29524 ||
        avg->runnable_avg != 29524 || avg->load_avg)
        return 3;
    now.low = 7;
    if (update_rt_rq_load_avg(now, &rq, 0) || avg->last_update_time.low != 7 ||
        avg->load_sum.low != 23359)
        return 4;
    avg = &rq.avg_dl;
    avg->last_update_time.low = ULONG_MAX - 1023;
    now.low = 1023 * 1024 + 13;
    now.high = 1;
    if (!update_dl_rq_load_avg(now, &rq, 1) || avg->last_update_time.high != 1 ||
        avg->last_update_time.low != now.low - 13 || avg->load_sum.low != 1002 ||
        avg->util_avg != 1266)
        return 5;
    /* Maximum T54 input exercises the full-width product and two
     * successive divisions for the last supported half-life. */
    rq_u64_t peak = { ULONG_MAX, ULONG_MAX };
    rq_u64_t decayed = k3_pelt_decay(peak, 1, runnable_avg_yN_inv);
    if (decayed.low != 1962692365324UL || decayed.high != 7462196652967UL)
        return 6;
    decayed = k3_pelt_decay(peak, 2016, runnable_avg_yN_inv);
    if (decayed.low != 6304606 || decayed.high)
        return 7;
    decayed = k3_pelt_decay(peak, 2017, runnable_avg_yN_inv);
    if (decayed.low || decayed.high) return 8;

    rq_u64_t elapsed;
    rq.clock = peak;
    rq.clock_task.low = ULONG_MAX;
    now.low = 2;
    now.high = 0;
    if (!k3_advance_rq_clock(&rq, now, &elapsed) ||
        elapsed.low != 3 || elapsed.high || rq.clock.low != 2 ||
        rq.clock.high || rq.clock_task.low != 2 || rq.clock_task.high != 1)
        return 9;
    now.low = 1;
    if (k3_advance_rq_clock(&rq, now, &elapsed) ||
        rq.clock.low != 2 || rq.clock_task.low != 2 || rq.clock_task.high != 1)
        return 10;
    return 0;
}

int main(void);
int main(void)
{
    int err = k3_pelt_ops();
    return err ? -err : 42;
}
