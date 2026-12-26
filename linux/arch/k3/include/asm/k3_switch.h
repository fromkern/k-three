/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_SWITCH_H
#define K3_SWITCH_H
#include <asm/k3_user.h>
struct task_struct;
struct kernel_clone_args;

/* At first entry r7 points to this record, above the callee's frame. */
struct k3_first_frame {
    int (*fn)(void *);
    void *arg;
    _Bool kthread;
    struct k3_user_frame user;
};

int k3_prepare_context(struct task_struct *task,
                       const struct kernel_clone_args *args,
                       void (*entry)(struct task_struct *));
#endif
