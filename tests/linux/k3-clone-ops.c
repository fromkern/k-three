/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/string.h>
#include <linux/sched/task.h>
#include <asm/k3_clone_args.h>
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
    unsigned long decoded = 0;
    __u64 wire = k3_clone_encode(ULONG_MAX);
    if (!k3_clone_decode(&wire, &decoded) || decoded != ULONG_MAX)
        return 2;
    if (!k3_wire_put(wire.octets, 8, 63, 1, 1) ||
        k3_clone_decode(&wire, &decoded) || decoded != ULONG_MAX ||
        k3_clone3_valid(&wire, 0))
        return 3;
    wire = k3_thread_flags(CLONE_FS + CLONE_FILES + CLONE_VM + SIGCHLD);
    if (!k3_clone_decode(&wire, &decoded) ||
        decoded != CLONE_FS + CLONE_FILES + CLONE_VM + CLONE_UNTRACED)
        return 4;
    wire = k3_clone_encode(CLONE_NEWTIME + 4294967296UL);
    if (!k3_clone3_valid(&wire, SIGCHLD) ||
        !k3_clone_requested(&wire, K3_CLONE_CLEAR_SIGHAND))
        return 5;
    if (!k3_wire_put(wire.octets, 8, K3_CLONE_SIGHAND, 1, 1) ||
        k3_clone3_valid(&wire, 0))
        return 6;
    wire = k3_clone_encode(CLONE_THREAD);
    if (k3_clone3_valid(&wire, SIGCHLD) || !k3_clone3_valid(&wire, 0))
        return 7;
    wire = k3_clone_encode(CLONE_DETACHED);
    if (k3_clone3_valid(&wire, 0))
        return 8;
    if (!k3_unshare_valid(CLONE_NEWNET + CLONE_NEWTIME + CLONE_FS + CLONE_SYSVSEM) ||
        k3_unshare_valid(CLONE_IO) || k3_unshare_valid(CLONE_PIDFD) ||
        k3_unshare_valid(CLONE_SETTLS) || k3_unshare_valid(SIGCHLD))
        return 9;
    return 0;
}
