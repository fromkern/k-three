/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef TRINITAS_RUNTIME_H
#define TRINITAS_RUNTIME_H
#include "trklibc.h"
#define TR_RUNTIME_ARGS 32
#define TR_RUNTIME_ENV 32
#define TR_RUNTIME_STRING 2187
#define TR_RUNTIME_CELLS 19683
#define TR_RUNTIME_FINALIZERS 27
#define TR_RUNTIME_READY 0
#define TR_RUNTIME_RUNNING 1
#define TR_RUNTIME_FINALIZING 2
#define TR_RUNTIME_FINISHED 3
#define TR_RUNTIME_TERMINATING 4
#define TR_RUNTIME_RETURNED 5
#define TR_RUNTIME_INVALID -1
#define TR_RUNTIME_BOUNDS -2
#define TR_RUNTIME_STATE -3
#define TR_RUNTIME_CALLBACK -4
#define TR_RUNTIME_TERMINATION_RETURNED -5
#define TR_RUNTIME_UNAVAILABLE -6
struct tr_runtime_limits {
    int arguments;
    int environment;
    long string_cells; /* Includes each terminating NUL. */
    long total_cells;  /* All argument/environment character cells, including NUL. */
};
struct tr_runtime;
typedef long (*tr_runtime_main)(struct tr_runtime *runtime, void *context);
typedef int (*tr_runtime_finalizer)(void *context);
typedef int (*tr_runtime_terminator)(void *context, long status);
struct tr_runtime_handler {
    tr_runtime_finalizer call;
    void *context;
};
struct tr_runtime {
    struct tr_startup startup;
    struct tr_runtime_limits limits;
    struct tr_runtime_handler handlers[TR_RUNTIME_FINALIZERS];
    int environment_count;
    int handler_count;
    int phase;
    long character_cells;
    long status;
    int finalization_error;
    int callback_result;
    int termination_result;
};
/* Caller supplies mapped readable vector slots and strings with the documented
 * extents. Validation cannot discover mappings or authenticate an OS loader. */
int tr_runtime_init(struct tr_runtime *runtime, const struct tr_startup *startup,
                    const struct tr_runtime_limits *limits);
const char *tr_runtime_getenv(const struct tr_runtime *runtime, const char *name);
int tr_runtime_atexit(struct tr_runtime *runtime, tr_runtime_finalizer call, void *context);
/* Finish executes all registered handlers in reverse, then optional flush.
 * Nonzero callback results remain visible; later callbacks still run. */
int tr_runtime_finish(struct tr_runtime *runtime, long status,
                      tr_runtime_finalizer flush, void *context);
int tr_runtime_execute(struct tr_runtime *runtime, tr_runtime_main program, void *context,
                       tr_runtime_finalizer flush, void *flush_context);
/* A real terminator does not return. Any callback return is reported as failure,
 * regardless of callback result; no syscall/trap ABI is implied by this hook. */
int tr_runtime_terminate(struct tr_runtime *runtime, tr_runtime_terminator terminate,
                         void *context);
#endif
