/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_BOOT_TASK_H
#define K3_BOOT_TASK_H

#include <asm/k3_preempt.h>
#ifdef CONFIG_THREAD_INFO_IN_TASK
#error T27 boot requires thread_info at the base of the initial stack
#endif

/* The stack grows down from the end of the allocation. The first cells
 * belong to thread_info, followed by the Linux stack-end marker. */
void k3_boot_bind_task(struct task_struct *task, struct thread_info *info);
void k3_boot_start(void) __attribute__((noreturn));

#endif
