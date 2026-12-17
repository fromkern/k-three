/* SPDX-License-Identifier: EUPL-1.2 */
#include "../../../kernel/sched/sched.h"
#define SCHED_FEAT(name, enabled) enabled,
static struct k3_sched_features features = {{
#include "../../../kernel/sched/features.h"
}};
#undef SCHED_FEAT
int k3_sched_capacity_ops(void);
int k3_sched_capacity_ops(void)
{
    __k3_u54 density = { BW_UNIT + SCHED_CAPACITY_SCALE - 1, 0 };
    if (!k3_dl_capacity_fits(density, SCHED_CAPACITY_SCALE)) return 1;
    density.low++;
    if (k3_dl_capacity_fits(density, SCHED_CAPACITY_SCALE)) return 2;
    density.low = 0;
    density.high = 1;
    if (k3_dl_capacity(density) != 129140163UL) return 3;
    density.high = SCHED_CAPACITY_SCALE;
    if (k3_dl_capacity_fits(density, 0UL - 1UL)) return 4;
    if (!k3_sched_feat_test(&features, __SCHED_FEAT_PLACE_LAG)) return 5;
    unsigned long initial = k3_sched_feat_report(&features);
    k3_sched_feat_set(&features, __SCHED_FEAT_PLACE_LAG, false);
    if (k3_sched_feat_report(&features) != initial - 1) return 6;
    k3_sched_feat_set(&features, __SCHED_FEAT_PLACE_LAG, true);
    if (k3_sched_feat_report(&features) != initial) return 7;
    return 0;
}
