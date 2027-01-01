/* SPDX-License-Identifier: EUPL-1.2 */
#include "kutils_app.h"
#include "ku_system.h"
#include "trlinux.h"
#include "ksh_storage.h"
#include "kfetch.h"
#include "ping.h"

extern struct ku_workspace kbox_workspace;
#ifdef K3_SERVICES
int kstatd(const struct tr_io *io, char **envp);
#endif

static int command(int argc, char **argv, char **envp)
{
    struct ku_platform platform;

    if (tr_native_io(&platform.io))
        return 125;
    platform.file_context = 0;
    platform.open_input = tr_open_input;
    platform.close_input = tr_close_input;
    if (!argc)
        return 2;
#ifdef K3_SERVICES
    if (!tr_strcmp(argv[0], "kstatd"))
        return argc == 1 ? kstatd(&platform.io, envp) : 2;
#endif
    if (!tr_strcmp(argv[0], "pid") || !tr_strcmp(argv[0], "id")) {
        struct ku_report out;
        out.used = 0;
        if (!tr_strcmp(argv[0], "pid")) {
            ku_add(&out, "pid=");
            ku_number(&out, tr_getpid());
            ku_add(&out, " ppid=");
            ku_number(&out, tr_syscall(__NR_getppid, 0, 0, 0));
        } else {
            ku_add(&out, "uid=");
            ku_number(&out, tr_syscall(__NR_getuid, 0, 0, 0));
            ku_add(&out, " gid=");
            ku_number(&out, tr_syscall(__NR_getgid, 0, 0, 0));
            ku_add(&out, " euid=");
            ku_number(&out, tr_syscall(__NR_geteuid, 0, 0, 0));
            ku_add(&out, " egid=");
            ku_number(&out, tr_syscall(__NR_getegid, 0, 0, 0));
        }
        ku_add(&out, "\n");
        return ku_flush(&platform.io, &out);
    }
    if (!tr_strcmp(argv[0], "wget"))
        return knet_wget(&platform.io, argc, argv);
    if (!tr_strcmp(argv[0], "dns"))
        return knet_dns(&platform.io, argc, argv);
    if (!tr_strcmp(argv[0], "ping"))
        return knet_ping(&platform.io, argc, argv);
    if (!tr_strcmp(argv[0], "kfetch")) {
        const char *term = 0;
        for (int i = 0; envp && envp[i]; i++)
            if (!tr_strncmp(envp[i], "TERM=", 5))
                term = envp[i] + 5;
        return kfetch_run(&platform.io, argc, argv, term, 1);
    }
    if (!tr_strcmp(argv[0], "ls") || !tr_strcmp(argv[0], "mkdir") ||
        !tr_strcmp(argv[0], "touch") || !tr_strcmp(argv[0], "rm") ||
        !tr_strcmp(argv[0], "mv") || !tr_strcmp(argv[0], "cp")) {
        struct ksh_command cmd;
        if (argc > KSH_ARGS)
            return 2;
        cmd.argc = argc;
        for (int i = 0; i < argc; i++)
            if (tr_strcpy_checked(cmd.args[i], KSH_WORD, argv[i]))
                return 2;
        if (tr_native_io(&terminal.raw))
            return 125;
        return !tr_strcmp(argv[0], "ls") ? ksh_ls(&cmd) : ksh_files(&cmd);
    }
    if (!tr_strcmp(argv[0], "uname"))
        return ku_uname(&platform.io, argc, argv);
    if (!tr_strcmp(argv[0], "free"))
        return ku_free(&platform.io, argc, argv);
    if (!tr_strcmp(argv[0], "uptime"))
        return ku_uptime(&platform.io, argc, argv);
    return ku_app(argc, argv, envp, &platform, &kbox_workspace);
}

static int error(const char *message, long result)
{
    struct tr_io io;
    char code[27];

    if (!tr_native_io(&io)) {
        tr_write_all(&io, 2, message, tr_strlen(message));
        if (result < 0 && tr_format_long(result, code, sizeof(code)) >= 0)
            tr_write_all(&io, 2, code, tr_strlen(code));
        tr_write_all(&io, 2, "\n", 1);
    }
    return result < 0 ? 125 : 2;
}

/* Run the writer in a private clone. The original kbox consumes the
 * stream. Close the reader before waiting even if the consumer stopped
 * early, so a blocked writer receives SIGPIPE instead of hanging PID 1. */
static int pipeline(int argc, char **argv, char **envp)
{
    int fd[2], at, status;
    long pid, result;

    for (at = 1; at < argc && tr_strcmp(argv[at], "--"); at++)
        ;
    if (at < 2 || at + 1 >= argc)
        return error("usage: run pipe PRODUCER [args...] -- CONSUMER [args...]", 0);
    argv[at] = 0;
    result = tr_syscall(__NR_pipe, (long)fd, 0, 0);
    if (result < 0)
        return error("pipe: pipe ", result);
    /* Linux's legacy clone selector takes SIGCHLD in its low octet.
     * No shared VM, shared files or TLS. */
    pid = tr_syscall(__NR_clone, 17, 0, 0);
    if (pid < 0) {
        tr_close_input(0, fd[0]);
        tr_close_input(0, fd[1]);
        return error("pipe: clone ", pid);
    }
    if (!pid) {
        tr_close_input(0, fd[0]);
        if (fd[1] != 1) {
            result = tr_syscall(__NR_dup3, fd[1], 1, 0);
            tr_close_input(0, fd[1]);
            if (result < 0)
                return error("pipe: dup3 stdout ", result);
        }
        return command(at - 1, argv + 1, envp);
    }
    tr_close_input(0, fd[1]);
    if (fd[0] != 0) {
        result = tr_syscall(__NR_dup3, fd[0], 0, 0);
        tr_close_input(0, fd[0]);
    }
    status = result < 0 ? error("pipe: dup3 stdin ", result) :
             command(argc - at - 1, argv + at + 1, envp);
    if (result >= 0)
        tr_close_input(0, 0);
    do {
        result = tr_syscall(__NR_waitpid, pid, 0, 0);
    } while (result == -4); /* EINTR */
    if (result < 0)
        return error("pipe: waitpid ", result);
    return status;
}

void tr_linux_start(int argc, char **argv, char **envp)
{
    int status;

    if (argc && (argv[0][0] == '/' || argv[0][0] == '.')) {
        argc--;
        argv++;
    }
    if (argc && !tr_strcmp(argv[0], "pipe"))
        status = pipeline(argc, argv, envp);
    else
        status = command(argc, argv, envp);
    tr_syscall(__NR_exit, status, 0, 0);
    __builtin_trap();
}
