/* SPDX-License-Identifier: EUPL-1.2 */
/* Kbuild console profile. Keep builtins local and use "run" for a
 * synchronous child with private memory and a copied descriptor table. */
#include "kutils_app.h"
#include "trlinux.h"

#define K3_EINTR 4
#define K3_O_CLOEXEC 02000000

static void report(const struct ku_platform *platform, const char *what, long error)
{
    char code[27];
    tr_write_all(&platform->io, 2, what, tr_strlen(what));
    if (tr_format_long(error, code, sizeof(code)) >= 0)
        tr_write_all(&platform->io, 2, code, tr_strlen(code));
    tr_write_all(&platform->io, 2, "\n", 1);
}

int k3_launch(int argc, char **argv, char **envp,
              const struct ku_platform *platform, struct ku_workspace *workspace)
{
    long child, result, exec_error;
    int fd[2];
    int status = 0;
    const char *path;

    if (argc < 1 || tr_strcmp(argv[0], "run"))
        return ku_app(argc, argv, envp, platform, workspace);
    if (argc < 2 || !argv[1][0]) {
        const char *usage = "usage: run APPLET|/path [args...]\n";
        tr_write_all(&platform->io, 2, usage, tr_strlen(usage));
        return 2;
    }
    path = argv[1][0] == '/' || argv[1][0] == '.' ? argv[1] : "/bin/kbox";
    /* The child reports the actual exec errno through a one-cell pipe.
     * Successful exec closes its writer before entering the new image. */
    result = tr_syscall(__NR_pipe2, (long)fd, K3_O_CLOEXEC, 0);
    if (result < 0) {
        report(platform, "run: pipe2 ", result);
        return 125;
    }
    child = tr_syscall(__NR_fork, 0, 0, 0);
    if (child < 0) {
        tr_close_input(0, fd[0]);
        tr_close_input(0, fd[1]);
        report(platform, "run: fork ", child);
        return 125;
    }
    if (!child) {
        tr_close_input(0, fd[0]);
        exec_error = tr_syscall(__NR_execve, (long)path, (long)(argv + 1), (long)envp);
        do {
            result = tr_syscall(__NR_write, fd[1], (long)&exec_error, 1);
        } while (result == -K3_EINTR);
        if (result != 1)
            report(platform, "run: execve ", exec_error);
        tr_syscall(__NR_exit, exec_error == -TR_LINUX_ENOENT ? 127 : 126, 0, 0);
        __builtin_trap();
    }
    tr_close_input(0, fd[1]);
    do {
        result = tr_syscall(__NR_read, fd[0], (long)&exec_error, 1);
    } while (result == -K3_EINTR);
    tr_close_input(0, fd[0]);
    if (result == 1)
        report(platform, "run: execve ", exec_error);
    else if (result)
        report(platform, "run: read pipe ", result);
    do {
        result = tr_syscall(__NR_waitpid, child, (long)&status, 0);
    } while (result == -K3_EINTR);
    if (result != child) {
        report(platform, "run: waitpid ", result);
        return 125;
    }
    /* Linux wait status is an external numeric record. */
    return status % 128 ? 128 + status % 128 : status / 256 % 256;
}
