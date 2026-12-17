// SPDX-License-Identifier: GPL-2.0
#include <asm/k3_reclaim.h>

int k3_reclaim_ops(void)
{
    __k3_u54 d = k3_slab_delta(80, 2, 3);
    if (d.high || d.low != 10 || k3_slab_budget(80, 5, &d, 8) != 7)
        return 1;
    if (k3_slab_budget(80, 5, &d, 16) || k3_slab_budget(80, 155, &d, 0) != 160)
        return 2;
    d = k3_slab_delta(81, 27, 0);
    if (d.high || d.low != 40)
        return 3;
    d = k3_slab_delta(LONG_MAX, 0, 1);
    if (d.high != 1 || d.low != 7625597484985UL ||
        k3_slab_budget(LONG_MAX, 0, &d, 1) != LONG_MAX)
        return 4;
    d = k3_slab_delta(LONG_MAX, 0, 2);
    if (d.high || d.low != 7625597484986UL ||
        k3_slab_budget(LONG_MAX, 2, &d, 3812798742497UL) != LONG_MAX - 2)
        return 5;
    d = k3_slab_delta(LONG_MAX, 27, 1);
    if (d.low || d.high)
        return 6;
    return 0;
}
