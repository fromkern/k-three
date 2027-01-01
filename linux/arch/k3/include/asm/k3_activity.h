/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_ACTIVITY_H
#define K3_ACTIVITY_H

#include <linux/capability.h>
#include <linux/kernel_stat.h>
#include <linux/sched/signal.h>
#include <linux/uaccess.h>
#include <asm/k3_math54.h>
#include <uapi/asm/k3_activity.h>

/* Snapshot the UP scheduler's native nanosecond counters before dividing.
 * Guest and guest_nice, if present, are already included in user/nice. */
static inline long k3_activity_ms(__k3_u54 *value)
{
    k3_u54_div_word(value, 1000000UL);
    if (value->high || value->low > LONG_MAX)
        return -EOVERFLOW;
    return value->low;
}

static inline long k3_sys_activity(struct k3_activity __user *dst,
                                   long cells, long first)
{
    struct k3_activity result;
    struct task_struct *task;
    struct kernel_cpustat stats;
    __k3_u54 *v = stats.cpustat;
    unsigned long flags;

    _Static_assert(sizeof(struct k3_process_row) == TASK_COMM_LEN + 2,
                   "native task row");
    if (cells != sizeof(result) || first < 0)
        return -EINVAL;
    if (!capable(CAP_SYS_PTRACE))
        return -EPERM;
    memset(&result, 0, sizeof(result));
    local_irq_save(flags);
    stats = *kcpustat_this_cpu;
    local_irq_restore(flags);
    if (!k3_u54_add(&v[CPUTIME_USER], &v[CPUTIME_NICE], &v[CPUTIME_USER]) ||
        !k3_u54_add(&v[CPUTIME_SYSTEM], &v[CPUTIME_IRQ], &v[CPUTIME_SYSTEM]) ||
        !k3_u54_add(&v[CPUTIME_SYSTEM], &v[CPUTIME_SOFTIRQ], &v[CPUTIME_SYSTEM]) ||
        !k3_u54_add(&v[CPUTIME_IDLE], &v[CPUTIME_IOWAIT], &v[CPUTIME_IDLE]))
        return -EOVERFLOW;
    result.user_ms = k3_activity_ms(&v[CPUTIME_USER]);
    result.system_ms = k3_activity_ms(&v[CPUTIME_SYSTEM]);
    result.idle_ms = k3_activity_ms(&v[CPUTIME_IDLE]);
    if (result.user_ms < 0 || result.system_ms < 0 || result.idle_ms < 0)
        return -EOVERFLOW;

    rcu_read_lock();
    for_each_process(task) {
        struct k3_process_row *row;
        pid_t pid = task_pid_vnr(task);
        if (!pid)
            continue;
        if (result.total++ < first || result.count == K3_ACTIVITY_ROWS)
            continue;
        row = &result.rows[result.count++];
        row->pid = pid;
        row->state = task_state_to_char(task);
        get_task_comm(row->name, task);
    }
    rcu_read_unlock();
    return copy_to_user(dst, &result, sizeof(result)) ? -EFAULT : 0;
}
#endif
