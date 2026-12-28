/* SPDX-License-Identifier: EUPL-1.2 */
#include "boot.h"
#include "ksh_console.h"
#include "trentry.h"
#include "trlinux.h"

static long kinit_console(struct tr_runtime *runtime, void *context)
{
    (void)context;
#ifdef K3_SERVICES
    if (tr_getpid() <= 1 || tr_syscall(__NR_getppid, 0, 0, 0) != 1 ||
        ksh_console_init(runtime) || ksh_console_open()) return 125;
#else
    struct ki_boot boot;
    int action = ki_boot_init_console(&boot);
    while (action > 0) {
        long result;
        if (action == KI_BOOT_GETPID)
            result = tr_getpid();
        else if (action == KI_BOOT_ENVIRONMENT)
            result = ksh_console_init(runtime);
        else if (action == KI_BOOT_CONSOLE_SHELL)
            result = ksh_console_open();
        else
            return 125;
        action = ki_boot_ack(&boot, action, result, 0);
    }
    if (action != KI_BOOT_NONE || boot.state != KI_BOOT_RUNNING) return 125;
#endif
    return ksh_console_run();
}

void tr_linux_start(int argc, char **argv, char **envp)
{
    struct tr_runtime runtime;
    struct tr_runtime_limits limits;
    struct tr_entry_options options;
    limits.arguments = TR_RUNTIME_ARGS;
    limits.environment = TR_RUNTIME_ENV;
    limits.string_cells = TR_RUNTIME_STRING;
    limits.total_cells = TR_RUNTIME_CELLS;
    options.runtime = &runtime;
    options.limits = &limits;
    options.program = kinit_console;
    options.program_context = 0;
    options.flush = 0;
    options.flush_context = 0;
    int result = tr_entry_call(argc, argv, envp, &options);
    tr_syscall(__NR_exit, result ? 126 : runtime.status, 0, 0);
}
