/* SPDX-License-Identifier: EUPL-1.2 */
#include "trruntime.h"

static int bounded_string(const char *text, long limit, long *length)
{
    long i;
    if (!text) return TR_RUNTIME_INVALID;
    for (i = 0; i < limit; i++) {
        if (!text[i]) { *length = i + 1; return 0; }
    }
    return TR_RUNTIME_BOUNDS;
}

static int add_cells(long *total, long count, long limit)
{
    if (count > limit - *total) return TR_RUNTIME_BOUNDS;
    *total += count;
    return 0;
}

int tr_runtime_init(struct tr_runtime *r, const struct tr_startup *s,
                    const struct tr_runtime_limits *limits)
{
    int i;
    int env_count = 0;
    long cells = 0;
    long length;
    if (!r || !s || !limits || !s->argv || !s->envp ||
        limits->arguments < 0 || limits->arguments > TR_RUNTIME_ARGS ||
        limits->environment < 0 || limits->environment > TR_RUNTIME_ENV ||
        limits->string_cells < 1 || limits->string_cells > TR_RUNTIME_STRING ||
        limits->total_cells < 1 || limits->total_cells > TR_RUNTIME_CELLS ||
        s->argc < 0 || s->argc > limits->arguments) return TR_RUNTIME_INVALID;
    for (i = 0; i < s->argc; i++) {
        int result = bounded_string(s->argv[i], limits->string_cells, &length);
        if (result) return result;
        if (add_cells(&cells, length, limits->total_cells)) return TR_RUNTIME_BOUNDS;
    }
    if (s->argv[s->argc]) return TR_RUNTIME_INVALID;
    for (i = 0; i <= limits->environment; i++) {
        int result;
        long j = 0;
        if (!s->envp[i]) { env_count = i; break; }
        if (i == limits->environment) return TR_RUNTIME_BOUNDS;
        result = bounded_string(s->envp[i], limits->string_cells, &length);
        if (result) return result;
        if (add_cells(&cells, length, limits->total_cells)) return TR_RUNTIME_BOUNDS;
        while (s->envp[i][j] && s->envp[i][j] != '=') j++;
        if (!j || s->envp[i][j] != '=') return TR_RUNTIME_INVALID;
    }
    r->startup.argc = s->argc;
    r->startup.argv = s->argv;
    r->startup.envp = s->envp;
    r->limits.arguments = limits->arguments;
    r->limits.environment = limits->environment;
    r->limits.string_cells = limits->string_cells;
    r->limits.total_cells = limits->total_cells;
    r->environment_count = env_count;
    r->handler_count = 0;
    r->phase = TR_RUNTIME_READY;
    r->character_cells = cells;
    r->status = 0;
    r->finalization_error = 0;
    r->callback_result = 0;
    r->termination_result = 0;
    return 0;
}

const char *tr_runtime_getenv(const struct tr_runtime *r, const char *name)
{
    long length = 0;
    int i;
    if (!r || !name || r->phase < TR_RUNTIME_READY || r->phase > TR_RUNTIME_RETURNED) return 0;
    while (length < r->limits.string_cells && name[length] && name[length] != '=') length++;
    if (!length || length == r->limits.string_cells || name[length]) return 0;
    for (i = 0; i < r->environment_count; i++) {
        long j = 0;
        const char *entry = r->startup.envp[i];
        while (j < length && entry[j] && entry[j] == name[j]) j++;
        if (j == length && entry[j] == '=') return entry + j + 1;
    }
    return 0;
}

int tr_runtime_atexit(struct tr_runtime *r, tr_runtime_finalizer call, void *context)
{
    int i;
    if (!r || !call) return TR_RUNTIME_INVALID;
    if (r->phase != TR_RUNTIME_READY && r->phase != TR_RUNTIME_RUNNING) return TR_RUNTIME_STATE;
    if (r->handler_count >= TR_RUNTIME_FINALIZERS) return TR_RUNTIME_BOUNDS;
    i = r->handler_count++;
    r->handlers[i].call = call;
    r->handlers[i].context = context;
    return 0;
}

static void callback_result(struct tr_runtime *r, int result)
{
    if (result && !r->finalization_error) {
        r->finalization_error = TR_RUNTIME_CALLBACK;
        r->callback_result = result;
    }
}

int tr_runtime_finish(struct tr_runtime *r, long status,
                      tr_runtime_finalizer flush, void *context)
{
    if (!r || status < TR_WORD_MIN || status > TR_WORD_MAX) return TR_RUNTIME_INVALID;
    if (r->phase != TR_RUNTIME_READY && r->phase != TR_RUNTIME_RUNNING) return TR_RUNTIME_STATE;
    r->phase = TR_RUNTIME_FINALIZING;
    r->status = status;
    while (r->handler_count > 0) {
        int index = --r->handler_count;
        callback_result(r, r->handlers[index].call(r->handlers[index].context));
    }
    if (flush) callback_result(r, flush(context));
    r->phase = TR_RUNTIME_FINISHED;
    return r->finalization_error;
}

int tr_runtime_execute(struct tr_runtime *r, tr_runtime_main program, void *context,
                       tr_runtime_finalizer flush, void *flush_context)
{
    long status;
    if (!r || !program) return TR_RUNTIME_INVALID;
    if (r->phase != TR_RUNTIME_READY) return TR_RUNTIME_STATE;
    r->phase = TR_RUNTIME_RUNNING;
    status = program(r, context);
    /* A cooperative application may finish explicitly and immediately return. */
    if (r->phase == TR_RUNTIME_FINISHED) return r->finalization_error;
    if (r->phase != TR_RUNTIME_RUNNING) return TR_RUNTIME_STATE;
    return tr_runtime_finish(r, status, flush, flush_context);
}

int tr_runtime_terminate(struct tr_runtime *r, tr_runtime_terminator terminate,
                         void *context)
{
    if (!r) return TR_RUNTIME_INVALID;
    if (r->phase != TR_RUNTIME_FINISHED) return TR_RUNTIME_STATE;
    if (!terminate) return TR_RUNTIME_UNAVAILABLE;
    r->phase = TR_RUNTIME_TERMINATING;
    r->termination_result = terminate(context, r->status);
    r->phase = TR_RUNTIME_RETURNED;
    return TR_RUNTIME_TERMINATION_RETURNED;
}
