/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/string.h>
#include <linux/sched/task.h>
int k3_clone_ops(void);
int k3_clone_ops(void)
{
    struct kernel_clone_args args = { .stack = 7625597484986UL };
    for (int i = 0; i < 16; i++) {
        args.kthread = i % 2;
        args.io_thread = (i / 2) % 2;
        args.user_worker = (i / 4) % 2;
        args.no_files = i / 8;
        if (args.kthread + 2 * args.io_thread + 4 * args.user_worker +
                8 * args.no_files != i || args.stack != 7625597484986UL)
            return 1;
    }
    return 0;
}
