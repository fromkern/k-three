/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_SIGCHLD_H
#define K3_SIGCHLD_H

#include <linux/jiffies.h>

/* Linux adds unsigned counters before converting to clock ticks. Preserve
 * carry and modulo-3^54 wrap, then narrow once at the T27 siginfo field. */
static inline __kernel_clock_t k3_sigchld_ticks(__k3_u54 ns, const __k3_u54 *group)
{
    if (group) {
        unsigned int low = ns.low + group->low;
        ns.high = ns.high + group->high + (low < ns.low);
        ns.low = low;
    }
    __k3_u54 ticks = nsec_to_clock_t(ns);
    return (__kernel_clock_t)ticks.low;
}
#endif
