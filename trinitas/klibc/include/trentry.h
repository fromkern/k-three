/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef TRINITAS_ENTRY_H
#define TRINITAS_ENTRY_H
#include "trruntime.h"
struct tr_entry_options {
    struct tr_runtime *runtime;
    struct tr_runtime_limits *limits;
    tr_runtime_main program;
    void *program_context;
    tr_runtime_finalizer flush;
    void *flush_context;
};
/* Normal t27-word-v1 C ABI entry, not a kernel _start/stack/trap contract.
 * Return0 means callbacks completed; actual program status lives in runtime.
 * Does not terminate the process. The loader adapter must use a verified exit
 * interface and treat any returned termination attempt as failure. */
int tr_entry_call(int argc, char **argv, char **envp, const struct tr_entry_options *options);
#endif
