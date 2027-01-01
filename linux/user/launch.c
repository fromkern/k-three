/* SPDX-License-Identifier: EUPL-1.2 */
#include "ksh_storage.h"
#include "trlinux.h"
#include "k3_jobs.h"
#include "ping.h"
#ifdef K3_SERVICES
#include "kcontrol.h"
#endif

/* Called from the console's applet dispatch. The job launcher has already
 * installed this stage's descriptor table and process group before exec. */
int k3_launch(int argc, char **argv, char **envp,
              const struct ku_platform *platform, struct ku_workspace *workspace)
{
    long result, exec_error;
    const char *path;
    char code[27];

#ifdef K3_SERVICES
    if (argc && kc_command(argv[0]))
        return kc_run(argc, argv, envp, &platform->io);
#endif
    if (argc && !tr_strcmp(argv[0], "wget"))
        return knet_wget(&platform->io, argc, argv);
    if (argc && !tr_strcmp(argv[0], "dns"))
        return knet_dns(&platform->io, argc, argv);
    if (argc && !tr_strcmp(argv[0], "ping"))
        return knet_ping(&platform->io, argc, argv);
    if (argc && !tr_strcmp(argv[0], "run")) {
        if (argc < 2 || !argv[1][0]) {
            const char *usage = "usage: run APPLET|/path [args...]\n";
            tr_write_all(&platform->io, 2, usage, tr_strlen(usage));
            return 2;
        }
        argv++;
        argc--;
    } else if (!argc || (argv[0][0] != '/' && argv[0][0] != '.' &&
                         tr_strcmp(argv[0], "kwm") && tr_strcmp(argv[0], "kweb") &&
                         tr_strcmp(argv[0], "i3") && tr_strcmp(argv[0], "tde"))) {
        return ku_app(argc, argv, envp, platform, workspace);
    }
    path = (!tr_strcmp(argv[0], "kwm") || !tr_strcmp(argv[0], "kweb") ||
            !tr_strcmp(argv[0], "i3") || !tr_strcmp(argv[0], "tde")) ? "/bin/kwm" :
           argv[0][0] == '/' || argv[0][0] == '.' ? argv[0] : "/bin/kbox";
    exec_error = tr_syscall(__NR_execve, (long)path, (long)argv, (long)envp);
    result = 0;
    if (jobs.error_fd > 0) {
        do {
            result = tr_syscall(__NR_write, jobs.error_fd, (long)&exec_error, 1);
        } while (result == -K3_EINTR);
    }
    if (result != 1) {
        tr_write_all(&platform->io, 2, "run: execve ", 12);
        if (tr_format_long(exec_error, code, sizeof(code)) >= 0)
            tr_write_all(&platform->io, 2, code, tr_strlen(code));
        tr_write_all(&platform->io, 2, "\n", 1);
    }
    return exec_error == -TR_LINUX_ENOENT ? 127 : 126;
}
