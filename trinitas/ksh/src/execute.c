/* SPDX-License-Identifier: EUPL-1.2 */
#include "ksh_exec.h"
#define EXEC_MAX 3812798742493L
static int valid_fd(long fd) { return fd >= 3 && fd <= EXEC_MAX; }
static int remember(long *fds, int *count, long fd)
{
    int i;
    if (!valid_fd(fd) || *count == KSH_FD_CAP) return -1;
    for (i = 0; i < *count; i++) if (fds[i] == fd) return -1;
    fds[(*count)++] = fd;
    return 0;
}
static void close_all(const struct ksh_exec_ops *ops, long *fds, int *count,
                      struct ksh_exec_result *result)
{
    while (*count) {
        int error = ops->close(ops->context, fds[--(*count)]);
        if (error && !result->cleanup_error) result->cleanup_error = error;
    }
}
int ksh_execute_pipeline(const struct ksh_plan *plan, int first, int last,
    const struct ksh_environment *env, const struct ksh_exec_ops *ops,
    struct ksh_exec_result *r)
{
    long readers[KSH_COMMANDS], writers[KSH_COMMANDS];
    long fds[KSH_FD_CAP];
    long *pids;
    int count = 0, i, j, error = 0;
    struct ksh_launch launch;
    if (!r) return KSH_EXEC_INVALID;
    pids = r->pids;
    for (i = 0; i < KSH_COMMANDS; i++) { r->pids[i] = 0; r->waited[i] = 0; }
    r->status = 0; r->launched = 0; r->reaped = 0;
    r->failed_command = -1; r->adapter_error = 0; r->cleanup_error = 0;
    if (!plan || !env || first < 0 || last < first || last >= plan->count ||
        plan->count > KSH_COMMANDS || env->count < 0 || env->count > KSH_ENV)
        return KSH_EXEC_INVALID;
    for (i = first; i <= last; i++) {
        if (plan->commands[i].argc < 1 || plan->commands[i].argc > KSH_ARGS ||
            (i < last && !plan->commands[i].pipe_next) ||
            (i == last && plan->commands[i].pipe_next)) return KSH_EXEC_INVALID;
    }
    if (!ops || !ops->close || !ops->spawn || !ops->wait || !ops->cancel ||
        (first < last && !ops->pipe)) return KSH_EXEC_UNAVAILABLE;
    for (i = first; i <= last; i++) {
        const struct ksh_command *command = &plan->commands[i];
        if ((command->input[0] || command->output[0] || command->error[0]) &&
            !ops->open) return KSH_EXEC_UNAVAILABLE;
    }
    for (i = first; i < last; i++) {
        r->failed_command = i;
        error = ops->pipe(ops->context, &readers[i], &writers[i]);
        if (error) goto failed;
        if (remember(fds, &count, readers[i]) || remember(fds, &count, writers[i])) {
            error = KSH_EXEC_INVALID; goto failed;
        }
    }
    for (i = first; i <= last; i++) {
        long *selected;
        const char *path;
        int mode;
        int retained = count;
        r->failed_command = i;
        launch.command = &plan->commands[i];
        launch.environment = env;
        launch.input = i == first ? 0 : readers[i - 1];
        launch.output = i == last ? 1 : writers[i];
        launch.error = 2;
        for (j = 0; j < 3; j++) {
            if (j == 0) { selected = &launch.input; path = launch.command->input; mode = KSH_OPEN_INPUT; }
            else if (j == 1) { selected = &launch.output; path = launch.command->output;
                mode = launch.command->append ? KSH_OPEN_APPEND : KSH_OPEN_TRUNCATE; }
            else { selected = &launch.error; path = launch.command->error; mode = KSH_OPEN_TRUNCATE; }
            if (!path[0]) continue;
            error = ops->open(ops->context, path, mode, selected);
            if (error) goto failed;
            if (remember(fds, &count, *selected)) { error = KSH_EXEC_INVALID; goto failed; }
        }
        launch.close_count = count;
        for (j = 0; j < count; j++) launch.close_fds[j] = fds[j];
        error = ops->spawn(ops->context, &launch, &pids[r->launched]);
        if (error) goto failed;
        if (pids[r->launched] <= 1 || pids[r->launched] > EXEC_MAX) {
            error = KSH_EXEC_INVALID; goto failed;
        }
        for (j = 0; j < r->launched; j++) if (pids[j] == pids[r->launched]) {
            error = KSH_EXEC_INVALID; goto failed;
        }
        r->launched++;
        while (count > retained) {
            error = ops->close(ops->context, fds[--count]);
            if (error) goto failed;
        }
    }
    close_all(ops, fds, &count, r);
    if (r->cleanup_error) { error = r->cleanup_error; goto failed; }
    for (i = 0; i < r->launched; i++) {
        long status;
        error = ops->wait(ops->context, pids[i], &status);
        if (error) { r->failed_command = first + i; goto failed; }
        r->reaped++; r->waited[i] = 1;
        if (status < 0 || status > EXEC_MAX) {
            if (!r->adapter_error) r->adapter_error = KSH_EXEC_INVALID;
        }
        r->status = status;
    }
    r->failed_command = -1;
    return r->adapter_error ? KSH_EXEC_ADAPTER : 0;
failed:
    r->adapter_error = error;
    close_all(ops, fds, &count, r);
    for (i = 0; i < r->launched; i++) {
        int cleanup;
        if (r->waited[i]) continue;
        cleanup = ops->cancel(ops->context, pids[i]);
        if (cleanup && !r->cleanup_error) r->cleanup_error = cleanup;
    }
    for (i = 0; i < r->launched; i++) {
        long status;
        int cleanup;
        if (r->waited[i]) continue;
        cleanup = ops->wait(ops->context, pids[i], &status);
        if (!cleanup) { r->reaped++; r->waited[i] = 1; }
        else if (!r->cleanup_error) r->cleanup_error = cleanup;
    }
    return KSH_EXEC_ADAPTER;
}
