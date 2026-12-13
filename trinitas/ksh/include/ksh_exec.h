/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef TRINITAS_KSH_EXEC_H
#define TRINITAS_KSH_EXEC_H
#include "ksh.h"
#define KSH_EXEC_UNAVAILABLE -1
#define KSH_EXEC_INVALID -2
#define KSH_EXEC_ADAPTER -3
#define KSH_FD_CAP 12
#define KSH_OPEN_INPUT 0
#define KSH_OPEN_TRUNCATE 1
#define KSH_OPEN_APPEND 2
struct ksh_launch {
    const struct ksh_command *command;
    const struct ksh_environment *environment;
    long input;
    long output;
    long error;
    long close_fds[KSH_FD_CAP];
    int close_count;
};
/* Internal platform contract, not Linux syscall conventions. All callbacks
 * return0 on success or a negative actual adapter error. spawn only succeeds
 * once it owns a child; wait reports a decoded native scalar exit status. */
struct ksh_exec_ops {
    void *context;
    int (*pipe)(void *context, long *reader, long *writer);
    int (*open)(void *context, const char *path, int mode, long *descriptor);
    int (*close)(void *context, long descriptor);
    int (*spawn)(void *context, const struct ksh_launch *launch, long *pid);
    int (*wait)(void *context, long pid, long *status);
    int (*cancel)(void *context, long pid);
};
struct ksh_exec_result {
    long status;
    int launched;
    int reaped;
    int failed_command;
    int adapter_error;
    int cleanup_error;
    long pids[KSH_COMMANDS];
    int waited[KSH_COMMANDS];
};
int ksh_execute_pipeline(const struct ksh_plan *plan, int first, int last,
    const struct ksh_environment *environment, const struct ksh_exec_ops *ops,
    struct ksh_exec_result *result);
/* Host reference only, implemented in host_exec.c, never a native binding. */
int ksh_host_exec_ops(struct ksh_exec_ops *ops);
#endif
