/* SPDX-License-Identifier: EUPL-1.2 */
#include "ksh_exec.h"
static struct ksh_environment ev_env;
static struct ksh_plan ev_plan;
static struct ksh_error ev_error;
static struct ksh_exec_result ev_result;
static struct ksh_exec_ops ev_ops;
static int ev_opened, ev_closed, ev_spawned, ev_waited, ev_cancelled;
static int ev_fail_spawn, ev_fail_wait, ev_fail_open;
static int ev_pipe(void *context, long *reader, long *writer)
{
    int *next = context;
    *reader = (*next)++; *writer = (*next)++;
    ev_opened += 2;
    return 0;
}
static int ev_open(void *context, const char *path, int mode, long *fd)
{
    int *next = context;
    if (!path[0] || mode < 0 || mode > 2) return -90;
    if (ev_fail_open) return -91;
    *fd = (*next)++; ev_opened++;
    return 0;
}
static int ev_close(void *context, long fd)
{
    (void)context;
    if (fd < 3) return -92;
    ev_closed++;
    return 0;
}
static int ev_spawn(void *context, const struct ksh_launch *launch, long *pid)
{
    (void)context;
    if (!launch->command->argc || launch->close_count > KSH_FD_CAP ||
        launch->input < 0 || launch->output < 0) return -93;
    if (ev_spawned == ev_fail_spawn) return -94;
    *pid = 10 + ev_spawned++;
    return 0;
}
static int ev_wait(void *context, long pid, long *status)
{
    (void)context;
    ev_waited++;
    if (pid == ev_fail_wait) return -95;
    *status = pid == 11 ? 7 : 0;
    return 0;
}
static int ev_cancel(void *context, long pid)
{
    (void)context;
    if (pid < 10) return -96;
    ev_cancelled++;
    return 0;
}
static int ev_parse(const char *text)
{
    int n = 0;
    while (text[n]) n++;
    return ksh_parse(text, n, &ev_env, &ev_plan, &ev_error);
}
static void ev_reset(int *next)
{
    *next = 3;
    ev_opened = 0; ev_closed = 0; ev_spawned = 0; ev_waited = 0; ev_cancelled = 0;
    ev_fail_spawn = -1; ev_fail_wait = -1; ev_fail_open = 0;
    ev_ops.context = next; ev_ops.pipe = ev_pipe; ev_ops.open = ev_open;
    ev_ops.close = ev_close; ev_ops.spawn = ev_spawn; ev_ops.wait = ev_wait;
    ev_ops.cancel = ev_cancel;
}
static int exec_vectors(void)
{
    int next;
    if (ksh_env_init(&ev_env)) return 1;
    ev_reset(&next);
    if (ev_parse("one | two > output")) return 2;
    if (ksh_execute_pipeline(&ev_plan, 0, 1, &ev_env, &ev_ops, &ev_result)) return 3;
    if (ev_result.status != 7 || ev_result.launched != 2 || ev_result.reaped != 2 ||
        ev_opened != 3 || ev_closed != 3 || !ev_result.waited[1]) return 4;
    ev_reset(&next); ev_fail_spawn = 1;
    if (ksh_execute_pipeline(&ev_plan, 0, 1, &ev_env, &ev_ops, &ev_result) != KSH_EXEC_ADAPTER) return 5;
    if (ev_cancelled != 1 || ev_waited != 1 || ev_opened != ev_closed || ev_result.adapter_error != -94) return 6;
    ev_reset(&next); ev_fail_wait = 10;
    if (ksh_execute_pipeline(&ev_plan, 0, 1, &ev_env, &ev_ops, &ev_result) != KSH_EXEC_ADAPTER) return 7;
    if (ev_result.reaped != 1 || ev_result.waited[0] || !ev_result.waited[1] || ev_result.pids[0] != 10) return 8;
    ev_reset(&next); ev_fail_open = 1;
    if (ksh_execute_pipeline(&ev_plan, 0, 1, &ev_env, &ev_ops, &ev_result) != KSH_EXEC_ADAPTER) return 9;
    if (ev_opened != ev_closed || ev_result.launched != 1 || ev_result.reaped != 1) return 10;
    ev_reset(&next); ev_ops.spawn = 0;
    if (ksh_execute_pipeline(&ev_plan, 0, 1, &ev_env, &ev_ops, &ev_result) != KSH_EXEC_UNAVAILABLE || ev_opened) return 11;
    ev_reset(&next);
    if (ev_parse("one | two | three | four")) return 12;
    if (ksh_execute_pipeline(&ev_plan, 0, 3, &ev_env, &ev_ops, &ev_result)) return 13;
    if (ev_opened != 6 || ev_closed != 6 || ev_spawned != 4 || ev_waited != 4) return 14;
    if (ksh_execute_pipeline(&ev_plan, 0, 4, &ev_env, &ev_ops, &ev_result) != KSH_EXEC_INVALID) return 15;
    return 0;
}
