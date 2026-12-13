/* SPDX-License-Identifier: EUPL-1.2 */
#include "trentry.h"
int tr_entry_call(int argc, char **argv, char **envp, const struct tr_entry_options *options)
{
    struct tr_startup startup;
    int result;
    if (!options || !options->runtime || !options->limits || !options->program)
        return TR_RUNTIME_INVALID;
    startup.argc = argc;
    startup.argv = argv;
    startup.envp = envp;
    result = tr_runtime_init(options->runtime, &startup, options->limits);
    if (result) return result;
    return tr_runtime_execute(options->runtime, options->program,
        options->program_context, options->flush, options->flush_context);
}
