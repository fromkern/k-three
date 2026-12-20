/* SPDX-License-Identifier: GPL-2.0-only */
#include "../../../kernel/sched/sched.h"
#include <asm/k3_dl_account.h>

int k3_dl_account_ops(void);
int k3_dl_account_ops(void)
{
    __k3_u54 zero = {}, one = {1, 0}, edge = {ULONG_MAX, 0};
    __k3_u54 unit = {BW_UNIT, 0}, half = {BW_UNIT / 2, 0};
    if (!k3_bw_less(edge, (__k3_u54){0, 1}) || k3_bw_less(edge, edge))
        return 1;
    if (k3_bw_exceeded(unit, SCHED_CAPACITY_SCALE, unit, half, half) ||
        !k3_bw_exceeded(unit, SCHED_CAPACITY_SCALE, unit, zero, one))
        return 2;
    if (k3_bw_exceeded(RUNTIME_INF, 0, unit, zero, unit) ||
        !k3_bw_exceeded(unit, SCHED_CAPACITY_SCALE / 2, half, zero, zero))
        return 3;

    /* now is one ns before wrap. The deadline is eleven ns away. */
    __k3_u54 deadline = {10, 0}, period = {10, 0}, budget = {3, 0};
    __k3_s54 lag = k3_dl_zero_lag(deadline, RUNTIME_INF, (__k3_s54){2, 0}, period, budget);
    if (lag.low != 5 || lag.high) return 4;
    lag = k3_dl_zero_lag(deadline, RUNTIME_INF, (__k3_s54){-2, 0}, period, budget);
    if (lag.low != 17 || lag.high) return 5;
    lag = k3_dl_zero_lag(zero, one, (__k3_s54){0, 1}, (__k3_u54){0, 2}, (__k3_u54){0, 1});
    if (lag.low != -1 || lag.high != -2 || k3_dl_sign(lag) >= 0) return 6;

    __k3_u54 relative = {4096, 0}, until = {2048, 0}, quota = {2048, 0};
    if (k3_dl_overflow_test(relative, (__k3_s54){2047, 0}, until, quota) ||
        !k3_dl_overflow_test(relative, (__k3_s54){2048, 0}, until, quota) ||
        k3_dl_overflow_test(relative, (__k3_s54){-1, 0}, until, quota))
        return 7;
    return 0;
}
