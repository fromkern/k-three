/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_THREAD_LIMITS_H
#define K3_THREAD_LIMITS_H
#include <asm/thread_info.h>

/* Cancel the page factor before multiplying. Linux budgets one eighth
 * of free memory for stacks. Both sizes count T27 cells. */
static inline unsigned long k3_stack_budget(unsigned long pages)
{
    _Static_assert(THREAD_SIZE >= PAGE_SIZE && THREAD_SIZE % PAGE_SIZE == 0,
                   "thread stack must span whole pages");
    return pages / (8UL * (THREAD_SIZE / PAGE_SIZE));
}
#endif
