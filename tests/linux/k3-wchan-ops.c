/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/sched.h>
#include <linux/sched/debug.h>

static void __sched scheduler_frame(void)
{
    barrier();
}

int k3_wchan_ops(void);
int k3_wchan_ops(void)
{
    static struct task_struct blocked;
    static unsigned long stack[THREAD_SIZE];
    unsigned long first = sizeof(struct thread_info) + 4;
    unsigned long caller = (unsigned long)k3_wchan_ops;

    blocked.stack = stack;
    blocked.thread.wait_frame = (unsigned long)&stack[first];
    blocked.__state = TASK_INTERRUPTIBLE;
    raw_spin_lock_init(&blocked.pi_lock);
    stack[first] = (unsigned long)&stack[first + 5];
    stack[first + 1] = (unsigned long)scheduler_frame;
    stack[first + 5] = (unsigned long)&stack[first + 10];
    stack[first + 6] = caller;
    if (!in_sched_functions(stack[first + 1]) || in_sched_functions(caller))
        return 1;
    if (get_wchan(&blocked) != caller) return 2;
    blocked.on_rq = 1;
    if (get_wchan(&blocked)) return 3;
    blocked.on_rq = 0;
    blocked.__state = TASK_RUNNING;
    if (get_wchan(&blocked)) return 4;
    blocked.__state = TASK_WAKING;
    if (get_wchan(&blocked)) return 5;
    blocked.__state = TASK_INTERRUPTIBLE;
    stack[first + 5] = (unsigned long)&stack[first];
    if (get_wchan(&blocked)) return 6;
    blocked.thread.wait_frame = (unsigned long)&stack[THREAD_SIZE - 1];
    if (get_wchan(&blocked)) return 7;
    blocked.thread.wait_frame = (unsigned long)stack;
    if (get_wchan(&blocked)) return 8;
    return 0;
}

int main(void);
int main(void)
{
    int err = k3_wchan_ops();
    return err ? -err : 42;
}
