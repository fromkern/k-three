/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_UAPI_ACTIVITY_H
#define K3_UAPI_ACTIVITY_H

/* r1 = output, r2 = record length in T27 cells, r4 = first process index.
 * Times are cumulative single-CPU milliseconds, not host wall time. */
#define __NR_k3_activity 206
#define K3_ACTIVITY_ROWS 12
struct k3_process_row {
    long pid;
    char state;
    char name[16];
};
struct k3_activity {
    long user_ms, system_ms, idle_ms;
    int total, count;
    struct k3_process_row rows[K3_ACTIVITY_ROWS];
};
#endif
