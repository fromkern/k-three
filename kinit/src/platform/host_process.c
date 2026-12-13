/* SPDX-License-Identifier: EUPL-1.2 */
#define _POSIX_C_SOURCE 200809L
#include "process.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

int ki_process_spawn(struct ki_child *child, char *const argv[])
{
    int fds[2];
    pid_t pid;
    if (!child || !argv || !argv[0] || argv[0][0] != '/') {
        errno = EINVAL;
        return -1;
    }
    if (pipe(fds) < 0) return -1;
    if (fcntl(fds[1], F_SETFD, FD_CLOEXEC) < 0 ||
        fcntl(fds[0], F_SETFL, O_NONBLOCK) < 0) {
        int saved = errno;
        close(fds[0]); close(fds[1]); errno = saved;
        return -1;
    }
    pid = fork();
    if (pid < 0) {
        int saved = errno;
        close(fds[0]); close(fds[1]); errno = saved;
        return -1;
    }
    if (pid == 0) {
        int error;
        char *environment[] = { "PATH=/sbin:/bin:/usr/sbin:/usr/bin",
            "HOME=/", "TERM=linux", NULL };
        struct sigaction action = {0};
        sigset_t empty;
        close(fds[0]);
        action.sa_handler = SIG_DFL;
        sigemptyset(&action.sa_mask);
        sigaction(SIGTERM, &action, NULL);
        sigaction(SIGINT, &action, NULL);
        sigaction(SIGCHLD, &action, NULL);
        sigemptyset(&empty);
        sigprocmask(SIG_SETMASK, &empty, NULL);
        execve(argv[0], argv, environment);
        error = errno;
        /* One small write to a private pipe, retried on EINTR. */
        while (write(fds[1], &error, sizeof(error)) < 0 && errno == EINTR) { }
        _exit(127);
    }
    close(fds[1]);
    child->pid = (long)pid;
    child->error_fd = fds[0];
    child->exec_known = 0;
    child->exec_error = 0;
    return 0;
}

int ki_process_exec_result(struct ki_child *child)
{
    int error = 0;
    ssize_t n;
    if (!child || child->pid <= 0) { errno = EINVAL; return -1; }
    if (child->exec_known) return child->exec_error ? -1 : 1;
    do { n = read(child->error_fd, &error, sizeof(error)); }
    while (n < 0 && errno == EINTR);
    if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return 0;
    if (n < 0) return -1;
    if (n > 0 && n != (ssize_t)sizeof(error)) error = EIO;
    close(child->error_fd);
    child->error_fd = -1;
    child->exec_known = 1;
    child->exec_error = error;
    return error ? -1 : 1;
}

int ki_process_signal(struct ki_child *child, int force)
{
    if (!child || child->pid <= 1) { errno = EINVAL; return -1; }
    return kill((pid_t)child->pid, force ? SIGKILL : SIGTERM);
}

int ki_process_reap(struct ki_child *child, int *failed)
{
    int status;
    pid_t result;
    if (!child || !failed || child->pid <= 1) { errno = EINVAL; return -1; }
    do { result = waitpid((pid_t)child->pid, &status, WNOHANG); }
    while (result < 0 && errno == EINTR);
    if (result <= 0) return result < 0 ? -1 : 0;
    *failed = !WIFEXITED(status) || WEXITSTATUS(status) != 0;
    if (child->error_fd >= 0) close(child->error_fd);
    child->error_fd = -1;
    child->pid = 0;
    return 1;
}

int ki_process_clock(long *milliseconds)
{
    struct timespec now;
    if (!milliseconds) { errno = EINVAL; return -1; }
    if (clock_gettime(CLOCK_MONOTONIC, &now) < 0) return -1;
    if (now.tv_sec < 0 || now.tv_sec > (3812798742493L - 999) / 1000) {
        errno = EOVERFLOW;
        return -1;
    }
    *milliseconds = now.tv_sec * 1000 + now.tv_nsec / 1000000;
    return 0;
}
