/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/dim.h>

static struct dim_sample begin, end;
static struct dim_stats stats;
static struct dim state;

int k3_net_dim(void);
int k3_net_dim(void)
{
    __k3_u54 count = { 3, 1 };

    if (k3_dim_count(count) != 2030534590UL ||
        k3_dim_gap(2, 65534, DIM_EVENT_PERIOD) != 4)
        return 1;
    begin.pkt_ctr = DIM_COUNT_PERIOD - 3;
    end.pkt_ctr = 2;
    end.byte_ctr = 401;
    end.comp_ctr = 35;
    begin.time.low = 1000;
    end.time.low = 999;
    if (dim_calc_stats(&begin, &end, &stats))
        return 2;
    end.time.low = 1999;
    if (dim_calc_stats(&begin, &end, &stats))
        return 3;
    end.time.low = 2001000;
    if (!dim_calc_stats(&begin, &end, &stats) || stats.ppms != 3 ||
        stats.bpms != 201 || stats.epms != 32 || stats.cpms != 18 ||
        stats.cpe_ratio != 56)
        return 4;
    end.time.low = 2000;
    end.comp_ctr = DIM_COUNT_PERIOD - 1;
    if (!dim_calc_stats(&begin, &end, &stats) ||
        stats.cpms != 4294967295000UL || stats.cpe_ratio != 6710886398UL)
        return 5;
    end.time.high = 1001;
    if (!dim_calc_stats(&begin, &end, &stats) || stats.bpms != 1 ||
        stats.cpms != 1 || stats.epms != 1)
        return 6;
    if (IS_SIGNIFICANT_DIFF(110, 100) || !IS_SIGNIFICANT_DIFF(111, 100) ||
        !IS_SIGNIFICANT_DIFF(89, 100) || IS_SIGNIFICANT_DIFF(1, 0) ||
        !IS_SIGNIFICANT_DIFF(0, 4294967295000UL))
        return 7;
    state.tune_state = DIM_GOING_RIGHT;
    state.steps_left = 2;
    state.steps_right = 1;
    if (!dim_on_top(&state))
        return 8;
    dim_turn(&state);
    if (state.tune_state != DIM_GOING_LEFT || state.steps_left)
        return 9;
    dim_park_on_top(&state);
    if (state.tune_state != DIM_PARKING_ON_TOP || state.steps_right)
        return 10;
    return 0;
}
