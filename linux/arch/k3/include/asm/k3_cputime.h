/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_CPUTIME_H
#define K3_CPUTIME_H
#include <asm/k3_math54.h>

/* Serial number order for deadlines less than half a cycle apart. */
_Bool k3_deadline_before(const __k3_u54 *a, const __k3_u54 *b);

/* All values count native nanoseconds. The caller holds the accounting lock.
 * The two distinct previous totals are updated together on success. An
 * unrepresentable input total returns false and preserves both outputs. */
_Bool k3_cputime_adjust(const __k3_u54 *user, const __k3_u54 *system,
                        const __k3_u54 *runtime, __k3_u54 *prev_user,
                        __k3_u54 *prev_system);
#endif
