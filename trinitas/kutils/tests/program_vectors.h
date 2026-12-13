/* SPDX-License-Identifier: EUPL-1.2 */
#include "kutils_entry.h"
static struct tr_runtime pv_runtime;
static struct tr_runtime_limits pv_limits = {4, 4, 81, 243};
static struct ku_workspace pv_workspace;
static struct ku_platform pv_platform;
static struct ku_application pv_app;
static struct tr_entry_options pv_options;
static char pv_output[81];
static int pv_used;
static long pv_write(void *context, long fd, const char *text, long count)
{
    long i;
    (void)context;
    if (fd != 1 || count < 0 || count > 80 - pv_used) return -TR_EIO;
    /* Deliberately short I/O to exercise runtime frontend write-all. */
    if (count > 2) count = 2;
    for (i = 0; i < count; i++) pv_output[pv_used++] = text[i];
    pv_output[pv_used] = 0;
    return count;
}
static int program_vectors(void)
{
    char *argv[3];
    char *envp[2];
    pv_used = 0;
    pv_platform.io.context = 0; pv_platform.io.read = 0; pv_platform.io.write = pv_write;
    pv_platform.file_context = 0; pv_platform.open_input = 0; pv_platform.close_input = 0;
    pv_app.platform = &pv_platform; pv_app.workspace = &pv_workspace;
    pv_options.runtime = &pv_runtime; pv_options.limits = &pv_limits;
    pv_options.program = ku_program; pv_options.program_context = &pv_app;
    pv_options.flush = 0; pv_options.flush_context = 0;
    argv[0] = "echo"; argv[1] = "native"; argv[2] = 0;
    envp[0] = "HOME=/"; envp[1] = 0;
    if (tr_entry_call(2, argv, envp, &pv_options)) return 1;
    if (pv_runtime.status != 0 || tr_strcmp(pv_output, "native\n")) return 2;
    argv[0] = "false"; argv[1] = 0;
    if (tr_entry_call(1, argv, envp, &pv_options) || pv_runtime.status != 1) return 3;
    argv[0] = "cat";
    if (tr_entry_call(1, argv, envp, &pv_options) || pv_runtime.status != KU_APP_UNAVAILABLE) return 4;
    return 0;
}
