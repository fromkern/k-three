/* SPDX-License-Identifier: EUPL-1.2 */
#include "../../../kernel/sched/sched.h"
#include <asm/k3_sched_attr.h>
static int check_attr_words(void)
{
    struct sched_attr attr = {};
    if (sizeof(attr) != SCHED_ATTR_SIZE_VER1 || !k3_attr_valid(&attr)) return 50;
    k3_put_attr_word(attr.sched_policy.octets, -1);
    k3_put_attr_word(attr.sched_nice.octets, -20);
    k3_put_attr_word(attr.sched_priority.octets, 99);
    if (k3_attr_signed(attr.sched_policy.octets) != -1 ||
        k3_attr_word(attr.sched_policy.octets) != 4294967295UL ||
        k3_attr_signed(attr.sched_nice.octets) != -20 ||
        k3_attr_word(attr.sched_priority.octets) != 99) return 51;
    k3_put_attr_word(attr.sched_nice.octets, -2147483648L);
    if (k3_attr_signed(attr.sched_nice.octets) != -2147483648L) return 52;
    k3_dl_store(&attr.sched_runtime, (__k3_u54){3, 1});
    if (k3_slice_changed(&attr, (__k3_u54){3, 1}) ||
        !k3_slice_changed(&attr, (__k3_u54){3, 0})) return 53;
    attr.sched_util_max.octets[3] = 256;
    if (k3_attr_valid(&attr)) return 54;
    return 0;
}

static int check_dl_params(void)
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

int k3_dl_params_ops(void);
int k3_dl_params_ops(void)
{
    int result = check_dl_params();
    if (result) return result;
    return check_attr_words();
}
