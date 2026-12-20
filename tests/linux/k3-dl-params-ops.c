/* SPDX-License-Identifier: EUPL-1.2 */
#include "../../../kernel/sched/sched.h"
int k3_dl_params_ops(void);
int k3_dl_params_ops(void)
{
    __k3_u54 runtime = {0, 1}, value;
    struct sched_attr dl = {};

    unsigned int decoded = 0;
    k3_sf_write(&dl.sched_flags, K3_SF_RECLAIM | K3_SF_OVERRUN | K3_SF_SUGOV);
    if (dl.sched_flags.octets[0] != 6 || dl.sched_flags.octets[3] != 16 ||
        k3_sf_read(&dl.sched_flags) != K3_SF_DL) return 41;
    dl.sched_flags.octets[4] = 1;
    if (k3_sf_decode(&dl.sched_flags, &decoded) || decoded) return 42;
    k3_sf_write(&dl.sched_flags, K3_SF_USER);
    if (dl.sched_flags.octets[0] != 127 || dl.sched_flags.octets[3]) return 43;
    dl.sched_flags.octets[0] = 128;
    if (k3_sf_decode(&dl.sched_flags, &decoded)) return 44;
    k3_sf_write(&dl.sched_flags, K3_SF_RESET);
    k3_dl_store(&dl.sched_runtime, (__k3_u54){1024, 0});
    k3_dl_store(&dl.sched_deadline, (__k3_u54){100000, 0});
    if (!k3_dl_valid(&dl, 100, 4194304)) return 45;
    k3_dl_store(&dl.sched_period, (__k3_u54){99999, 0});
    if (k3_dl_valid(&dl, 100, 4194304)) return 46;
    k3_dl_store(&dl.sched_period, (__k3_u54){4194304001UL, 0});
    if (k3_dl_valid(&dl, 100, 4194304)) return 47;
    k3_dl_store(&dl.sched_period, runtime);
    if (!k3_dl_value(&dl.sched_period, &value) || value.high != 1 || value.low) return 48;
    dl.sched_period.octets[7] = 128;
    if (k3_dl_valid(&dl, 100, ULONG_MAX)) return 49;
    return 0;
}
