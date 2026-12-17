/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_WCHAN_H
#define K3_WCHAN_H
#include <linux/sched/debug.h>
#include <linux/sched/task_stack.h>

/* Each T27 call pushes r6 then r3. At the callee's entry r3 points to
 * the previous frame and the next cell contains its return address.
 * Follow only complete records above thread_info, towards higher offsets.
 * Offsets are relative to the stack so signed address crossings are safe. */
static inline unsigned long __get_wchan(struct task_struct *task)
{
    unsigned long *base = try_get_task_stack(task);
    unsigned long pc = 0;
    if (!base)
        return 0;
    unsigned long slot = READ_ONCE(task->thread.wait_frame) - (unsigned long)base;
    while (slot >= sizeof(struct thread_info) && slot <= THREAD_SIZE - 2) {
        unsigned long next = READ_ONCE(base[slot]) - (unsigned long)base;
        unsigned long link = READ_ONCE(base[slot + 1]);
        if (next < slot + 2 || next > THREAD_SIZE || !link)
            break;
        if (!in_sched_functions(link)) {
            pc = link;
            break;
        }
        slot = next;
    }
    put_task_stack(task);
    return pc;
}
#endif
