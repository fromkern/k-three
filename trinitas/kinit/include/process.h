/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef KINIT_PROCESS_H
#define KINIT_PROCESS_H
/* This adapter is a host Linux reference implementation, never native proof. */
struct ki_child {
    long pid;
    int error_fd;
    int exec_known;
    int exec_error;
};
int ki_process_spawn(struct ki_child *child, char *const argv[]);
/* 0 pending; 1 executable loaded; -1 exec failed (errno in exec_error). */
int ki_process_exec_result(struct ki_child *child);
int ki_process_signal(struct ki_child *child, int force);
/* 0 pending; 1 reaped; -1 error. No wait-status encoding crosses this API. */
int ki_process_reap(struct ki_child *child, int *failed);
int ki_process_clock(long *milliseconds);
#endif
