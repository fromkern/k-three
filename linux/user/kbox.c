/* SPDX-License-Identifier: EUPL-1.2 */
#include "kutils_app.h"
#include "ku_system.h"
#include "trlinux.h"

extern struct ku_workspace kbox_workspace;

static int command(int argc, char **argv, char **envp)
{
    struct ku_platform platform;

    if (tr_native_io(&platform.io))
        return 125;
    platform.file_context = 0;
    platform.open_input = tr_open_input;
    platform.close_input = tr_close_input;
    if (argc && !tr_strcmp(argv[0], "/bin/kbox")) {
        argc--;
        argv++;
    }
    if (!argc)
        return 2;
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
    if (!tr_strcmp(argv[0], "uname"))
        return ku_uname(&platform.io, argc, argv);
    if (!tr_strcmp(argv[0], "free"))
        return ku_free(&platform.io, argc, argv);
    if (!tr_strcmp(argv[0], "uptime"))
        return ku_uptime(&platform.io, argc, argv);
    return ku_app(argc, argv, envp, &platform, &kbox_workspace);
}

void tr_linux_start(int argc, char **argv, char **envp)
{
    int status = command(argc, argv, envp);
    tr_syscall(__NR_exit, status, 0, 0);
    __builtin_trap();
}
