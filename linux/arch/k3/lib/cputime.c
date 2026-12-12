/* SPDX-License-Identifier: EUPL-1.2 */
#include <asm/k3_cputime.h>

static _Bool less(const __k3_u54 *a, const __k3_u54 *b)
{
    if (a->high != b->high) return a->high < b->high;
    return a->low < b->low;
}

static void difference(const __k3_u54 *a, const __k3_u54 *b, __k3_u54 *out)
{
    if (less(a, b)) __builtin_trap();
    unsigned int borrow = a->low < b->low;
    out->low = a->low - b->low;
    out->high = a->high - b->high - borrow;
}

_Bool k3_cputime_adjust(const __k3_u54 *user, const __k3_u54 *system,
                        const __k3_u54 *runtime, __k3_u54 *prev_user,
                        __k3_u54 *prev_system)
{
    __k3_u54 total, upper, scaled, remaining;
    /* Filter stale samples before scaling. The upper bound on system
     * time guarantees that user time cannot regress either. */
    if (!k3_u54_add(prev_user, prev_system, &total)) return 0;
    if (!less(&total, runtime)) return 1;
    difference(runtime, prev_user, &upper);
    if (!k3_u54_add(user, system, &total)) return 0;
    if (!system->low && !system->high) {
        scaled.low = 0;
        scaled.high = 0;
    } else if (!k3_u54_muldiv(system, runtime, &total, &scaled)) return 0;
    const __k3_u54 *selected = &scaled;
    if (less(selected, prev_system)) selected = prev_system;
    if (less(&upper, selected)) selected = &upper;
    difference(runtime, selected, &remaining);
    prev_system->low = selected->low;
    prev_system->high = selected->high;
    prev_user->low = remaining.low;
    prev_user->high = remaining.high;
    return 1;
}
