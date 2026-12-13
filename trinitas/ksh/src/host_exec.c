/* SPDX-License-Identifier: EUPL-1.2 */
/* Actual host POSIX reference bindings; excluded from native builds. */
#define _POSIX_C_SOURCE 200809L
#include "ksh_exec.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
static int host_fd(int fd)
{
    int original = fd;
    if (fd < 0) return -errno;
    if (fd < 3) {
        fd = fcntl(original, F_DUPFD, 3);
        close(original);
        if (fd < 0) return -errno;
    }
    if (fcntl(fd, F_SETFD, FD_CLOEXEC) < 0) { int saved = errno; close(fd); return -saved; }
    return fd;
}
static int host_pipe(void *context, long *reader, long *writer)
{
    int fds[2], first, second;
    (void)context;
    if (pipe(fds)) return -errno;
    first = host_fd(fds[0]);
    if (first < 0) { close(fds[1]); return first; }
    second = host_fd(fds[1]);
    if (second < 0) { close(first); return second; }
    *reader = first; *writer = second;
    return 0;
}
static int host_open(void *context, const char *path, int mode, long *descriptor)
{
    int fd, flags;
    (void)context;
    if (mode == KSH_OPEN_INPUT) flags = O_RDONLY;
    else if (mode == KSH_OPEN_TRUNCATE) flags = O_WRONLY | O_CREAT | O_TRUNC;
    else if (mode == KSH_OPEN_APPEND) flags = O_WRONLY | O_CREAT | O_APPEND;
    else return -EINVAL;
    fd = host_fd(open(path, flags, 0666));
    if (fd < 0) return fd;
    *descriptor = fd;
    return 0;
}
static int host_close(void *context, long fd)
{
    (void)context;
    return close((int)fd) ? -errno : 0;
}
static void host_exec(const struct ksh_launch *launch)
{
    char *argv[KSH_ARGS + 1];
    char *envp[KSH_ENV + 1];
    char values[KSH_ENV][KSH_KEY + KSH_VALUE + 1];
    char path[1024];
    int i, saved_error = ENOENT;
    const char *search;
    for (i = 0; i < launch->command->argc; i++) argv[i] = (char *)launch->command->args[i];
    argv[i] = NULL;
    for (i = 0; i < launch->environment->count; i++) {
        snprintf(values[i], sizeof(values[i]), "%s=%s", launch->environment->variables[i].key,
                 launch->environment->variables[i].value);
        envp[i] = values[i];
    }
    envp[i] = NULL;
    if (strchr(argv[0], '/')) {
        execve(argv[0], argv, envp);
        _exit(errno == ENOENT || errno == ENOTDIR ? 127 : 126);
    }
    search = ksh_env_get(launch->environment, "PATH");
    if (!search) search = "/bin:/usr/bin";
    do {
        const char *end = strchr(search, ':');
        size_t length = end ? (size_t)(end - search) : strlen(search);
        if (length + strlen(argv[0]) + 2 < sizeof(path)) {
            if (length) { memcpy(path, search, length); path[length] = '/'; strcpy(path + length + 1, argv[0]); }
            else strcpy(path, argv[0]);
            execve(path, argv, envp);
            if (errno != ENOENT && errno != ENOTDIR) saved_error = errno;
        } else saved_error = ENAMETOOLONG;
        if (!end) break;
        search = end + 1;
    } while (1);
    _exit(saved_error == ENOENT ? 127 : 126);
}
static int host_spawn(void *context, const struct ksh_launch *launch, long *pid)
{
    pid_t child;
    (void)context;
    child = fork();
    if (child < 0) return -errno;
    if (child == 0) {
        int i;
        struct sigaction action = {0};
        sigset_t empty;
        action.sa_handler = SIG_DFL;
        sigemptyset(&action.sa_mask);
        sigemptyset(&empty);
        if (sigaction(SIGINT, &action, NULL) || sigaction(SIGQUIT, &action, NULL) ||
            sigaction(SIGPIPE, &action, NULL) || sigprocmask(SIG_SETMASK, &empty, NULL)) _exit(126);
        if ((launch->input != 0 && dup2((int)launch->input, 0) < 0) ||
            (launch->output != 1 && dup2((int)launch->output, 1) < 0) ||
            (launch->error != 2 && dup2((int)launch->error, 2) < 0)) _exit(126);
        for (i = 0; i < launch->close_count; i++) close((int)launch->close_fds[i]);
        host_exec(launch);
        _exit(126);
    }
    *pid = child;
    return 0;
}
static int host_wait(void *context, long pid, long *status)
{
    int encoded;
    pid_t result;
    (void)context;
    do { result = waitpid((pid_t)pid, &encoded, 0); } while (result < 0 && errno == EINTR);
    if (result < 0) return -errno;
    *status = WIFEXITED(encoded) ? WEXITSTATUS(encoded) : 128 + WTERMSIG(encoded);
    return 0;
}
static int host_cancel(void *context, long pid)
{
    (void)context;
    if (pid <= 1) return -EINVAL;
    if (kill((pid_t)pid, SIGKILL) && errno != ESRCH) return -errno;
    return 0;
}
int ksh_host_exec_ops(struct ksh_exec_ops *ops)
{
    if (!ops) return -EINVAL;
    ops->context = NULL; ops->pipe = host_pipe; ops->open = host_open;
    ops->close = host_close; ops->spawn = host_spawn;
    ops->wait = host_wait; ops->cancel = host_cancel;
    return 0;
}
