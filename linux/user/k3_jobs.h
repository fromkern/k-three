/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_JOBS_H
#define K3_JOBS_H
#include "ksh.h"

#define K3_JOBS 8
#define K3_ASYNC 2
#define K3_EINTR 4
#define K3_SIGINT 2
#define K3_SIGKILL 9
#define K3_SIGTERM 15
#define K3_SIGCONT 18
#define K3_SIGSTOP 19

struct k3_job {
    int id, group, count, alive, stopped, status, stop_signal, exec_fd;
    int pid[KSH_COMMANDS], paused[KSH_COMMANDS];
    char label[243];
};
struct k3_job_table {
    struct k3_job slot[K3_JOBS];
    int serial, selected, shell, error_fd, last_pid, console_fd;
};
/* Record operations, not just the last destination. Earlier opens can
 * create files, truncate them or fail before a later redirect is reached. */
struct k3_redirect {
    int fd, append;
    char path[KSH_WORD];
};
struct k3_redirects {
    int count;
    struct k3_redirect items[KSH_ARGS];
};
extern struct k3_redirects redirects[KSH_COMMANDS];
int k3_redirects_fd(int stage, int fd);
int k3_redirect(int stage, int *saved);
int k3_restore_fds(int *saved);
extern struct k3_job_table jobs;
int k3_shell_command(struct ksh_command *cmd);
int k3_execute(int first, int last);
void k3_collect(void);
long k3_last_pid(void);
#endif
