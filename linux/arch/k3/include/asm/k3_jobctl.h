/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_NATIVE_JOBCTL_H
#define K3_NATIVE_JOBCTL_H

#include <linux/sched/jobctl.h>
#include <asm/irqflags.h>

/* Callers serialize group-stop decisions with sighand->siglock. Keep the
 * stop number separate from the two flag words, even for a retry. */
static inline bool k3_jobctl_valid(const struct k3_task_flags *mask, bool setting)
{
    struct k3_task_flags excess;
    k3_task_flags_copy(&excess, mask);
    k3_task_flags_clear(&excess, &JOBCTL_PENDING_MASK);
    if (setting) {
        k3_task_flags_clear(&excess, &JOBCTL_STOP_CONSUME);
        k3_task_flags_clear(&excess, &JOBCTL_TRAPPING);
        if (k3_task_flags_test(mask, &JOBCTL_TRAPPING) &&
            !k3_task_flags_test(mask, &JOBCTL_PENDING_MASK))
            return false;
    }
    return !excess.words[0] && !excess.words[1];
}

static inline void k3_jobctl_record(struct k3_jobctl *state,
                                    const struct k3_task_flags *mask,
                                    unsigned int signo)
{
    unsigned long irq = arch_local_irq_save();
    if (signo)
        state->stop_signal = signo;
    k3_task_flags_set(&state->flags, mask);
    arch_local_irq_restore(irq);
}

static inline bool k3_jobctl_clear_pending(struct k3_jobctl *state,
                                          const struct k3_task_flags *mask)
{
    struct k3_task_flags clear;
    k3_task_flags_copy(&clear, mask);
    if (k3_task_flags_test(mask, &JOBCTL_STOP_PENDING)) {
        k3_task_flags_set(&clear, &JOBCTL_STOP_CONSUME);
        k3_task_flags_set(&clear, &JOBCTL_STOP_DEQUEUED);
    }
    k3_task_flags_clear(&state->flags, &clear);
    return !k3_task_flags_test(&state->flags, &JOBCTL_PENDING_MASK);
}
#endif
