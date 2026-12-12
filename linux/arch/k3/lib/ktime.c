/* SPDX-License-Identifier: EUPL-1.2 */
#include <asm/k3_ktime.h>

_Bool k3_ktime_to_timespec64_cond(const __k3_s54 *kt, struct timespec64 *out)
{
    if (!kt->low && !kt->high) return 0;
    k3_ns_to_timespec64(kt, out);
    return 1;
}

void k3_ktime_divns(const __k3_s54 *kt, const __k3_s54 *divisor, __k3_s54 *out)
{
    __k3_s54 remainder;
    k3_s54_divmod(kt, divisor, out, &remainder);
}

void k3_ktime_to_us(const __k3_s54 *kt, __k3_s54 *out)
{
    __k3_s54 scale = {1000, 0};
    k3_ktime_divns(kt, &scale, out);
}

void k3_ktime_to_ms(const __k3_s54 *kt, __k3_s54 *out)
{
    __k3_s54 scale = {1000000, 0};
    k3_ktime_divns(kt, &scale, out);
}

void k3_ktime_add_safe(const __k3_s54 *a, const __k3_s54 *b, __k3_s54 *out)
{
    __k3_s54 zero = {0, 0};
    __k3_s54 limit = K3_TIME_MAX_INIT;
    if (k3_ktime_before(a, &zero) || k3_ktime_before(b, &zero) ||
        !k3_ktime_add(a, b, out)) {
        out->low = limit.low;
        out->high = limit.high;
    }
}
