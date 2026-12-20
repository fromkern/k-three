/* SPDX-License-Identifier: EUPL-1.2 */
#include "../../../kernel/sched/sched.h"
#include <asm/k3_eevdf.h>
#include <asm/k3_fair_params.h>
#define SCHED_FEAT(name, enabled) enabled,
static struct k3_sched_features features = {{
#include "../../../kernel/sched/features.h"
}};
#undef SCHED_FEAT
static struct static_key_true on = STATIC_KEY_TRUE_INIT;
static struct static_key_false off = STATIC_KEY_FALSE_INIT;
#include <asm/k3_sched_debug.h>
#include <linux/sched/loadavg.h>
static bool different(const char *a, const char *b)
{
    while (*a && *a == *b) { ++a; ++b; }
    return *a != *b;
}
static int check_load_debug(void)
{
    __k3_u54 zero = {}, one = {1, 0}, runtime = {0, 1};
    if (calc_load(ULONG_MAX, EXP_1, ULONG_MAX) != ULONG_MAX) return 34;
    if (calc_load(0, EXP_1, FIXED_1) != 164 ||
        calc_load(0, EXP_5, 1) != 1 || calc_load(1, EXP_15, 0) != 0) return 35;
    if (LOAD_INT(3072UL) != 1 || LOAD_FRAC(3072UL) != 50) return 36;
    char text[28];
    k3_sched_number(text, k3_rq_sub(zero, one), true);
    if (different(text, "0.000001")) return 37;
    k3_sched_number(text, k3_rq_sub(zero, (__k3_u54){1000003, 0}), true);
    if (different(text, "-1.000003")) return 38;
    k3_sched_number(text, runtime, true);
    if (different(text, "7625597.484987")) return 39;
    k3_sched_number(text, k3_rq_sub(zero, one), false);
    if (different(text, "-1")) return 40;
    return 0;
}

static int check_capacity(void)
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
    __k3_u54 period = {0, 2}, runtime = {0, 1}, zero = {};
    __k3_u54 value = to_ratio(period, runtime);
    if (value.high || value.low != BW_UNIT / 2) return 8;
    value = to_ratio(zero, runtime);
    if (value.high || value.low) return 9;
    value = to_ratio(zero, RUNTIME_INF);
    if (value.high || value.low != BW_UNIT) return 10;
    struct load_weight lw = { .weight = 15 };
    __k3_u54 delta = {123, 1};
    if (scale_load(1024UL) != NICE_0_LOAD) return 11;
    value = k3_fair_delta(delta, NICE_0_LOAD, &lw);
    if (lw.inv_weight != 286331153UL || value.high != 68 ||
        value.low != 2033492549854UL) return 12;
    value = k3_fair_delta(delta, 15, &lw);
    if (value.high || value.low != 7625597483334UL) return 13;
    __k3_u54 one = {1, 0}, two = {2, 0}, six = {6, 0};
    __k3_s54 key = k3_weighted_key(one, six, (__k3_u54){3, 0});
    if (key.low != -15 || key.high) return 14;
    value = k3_vruntime_floor(key, two);
    if (value.high != ULONG_MAX || value.low != ULONG_MAX - 7) return 15;
    __k3_s54 lag = k3_reweight_lag(key, 1, 2);
    if (lag.low != -7 || lag.high) return 16;
    lag = k3_clamp_lag(one, six, two);
    if (lag.low != -2 || lag.high) return 17;
    lag = k3_weighted_sum(key, key, true);
    if (lag.low || lag.high) return 18;
    value = k3_pelt_remove(one, two, 2, 3);
    if (value.high || value.low != 6) return 19;
    value = k3_pelt_remove(runtime, one, 2, 3);
    if (value.high || value.low != ULONG_MAX) return 20;
    if (ENQUEUE_RESTORE != DEQUEUE_SAVE || ENQUEUE_MOVE != DEQUEUE_MOVE ||
        ((ENQUEUE_DELAYED | ENQUEUE_HEAD) & ENQUEUE_MOVE)) return 21;
    if (k3_flags_word_clear(ENQUEUE_DELAYED | ENQUEUE_HEAD, ENQUEUE_DELAYED)
        != ENQUEUE_HEAD) return 22;
    lag = k3_place_lag(key, two, 1);
    if (lag.low != -22 || lag.high) return 23;
    lag = k3_place_lag(key, runtime, 1);
    if (lag.low != -15 || lag.high) return 24;
    struct sched_attr attr = {};
    int decoded_nice = 1;
    if (!k3_fair_params(&attr, &decoded_nice, &value) || decoded_nice ||
        value.low || value.high) return 25;
    if (!k3_wire_put(attr.sched_nice.octets, 4, 0, 32, 4294967276UL) ||
        !k3_wire_put(attr.sched_runtime.octets, 8, 0, 32, 1)) return 26;
    if (!k3_fair_params(&attr, &decoded_nice, &value) || decoded_nice != -20 ||
        value.low != 100000 || value.high) return 27;
    attr.sched_runtime.octets[7] = 128;
    if (!k3_fair_params(&attr, &decoded_nice, &value) || value.low != 100000000 ||
        value.high) return 28;
    attr.sched_runtime.octets[7] = 256;
    if (k3_fair_params(&attr, &decoded_nice, &value) || value.low != 100000000)
        return 29;
    attr.sched_runtime.octets[7] = 0;
    if (!k3_wire_put(attr.sched_nice.octets, 4, 0, 32, 20) ||
        k3_fair_params(&attr, &decoded_nice, &value) || decoded_nice != -20)
        return 30;
    if (!static_key_enabled(&on) || static_key_enabled(&off)) return 31;
    if (!static_branch_likely(&on) || static_branch_unlikely(&off)) return 32;
    atomic_set(&off.key.enabled, 2);
    atomic_set(&on.key.enabled, 0);
    if (static_key_enabled(&on.key) || !static_key_enabled(&off.key)) return 33;
    atomic_set(&off.key.enabled, 0);
    atomic_set(&on.key.enabled, 1);
    return 0;
}

int k3_sched_capacity_ops(void);
int k3_sched_capacity_ops(void)
{
    int result = check_capacity();
    if (result) return result;
    return check_load_debug();
}
