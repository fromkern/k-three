/* SPDX-License-Identifier: EUPL-1.2 */
#include "trruntime.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static struct tr_runtime runtime;
static struct tr_runtime_limits limits = {4, 4, 32, 128};
static char *arguments[] = {"program", "hello", NULL};
static char *environment[] = {"HOME=/", "X=first", "X=second", NULL};
static struct tr_startup startup = {2, arguments, environment};
static int order[TR_RUNTIME_FINALIZERS + 1];
static int count;
static int finalizer(void *context)
{
    int *number = context;
    order[count++] = *number;
    assert(tr_runtime_atexit(&runtime, finalizer, context) == TR_RUNTIME_STATE);
    assert(tr_runtime_finish(&runtime, 0, NULL, NULL) == TR_RUNTIME_STATE);
    return *number == 2 ? -123 : 0;
}
static int flush(void *context)
{
    int *number = context;
    order[count++] = *number;
    return 77;
}
static long application(struct tr_runtime *r, void *context)
{
    int *number = context;
    assert(r->phase == TR_RUNTIME_RUNNING && r->startup.argc == 2);
    assert(!strcmp(r->startup.argv[1], "hello"));
    assert(!strcmp(tr_runtime_getenv(r, "X"), "first"));
    assert(!tr_runtime_getenv(r, "X=") && !tr_runtime_getenv(r, "MISSING"));
    assert(tr_runtime_execute(r, application, context, NULL, NULL) == TR_RUNTIME_STATE);
    assert(!tr_runtime_atexit(r, finalizer, number));
    return TR_WORD_MIN;
}
static int terminated(void *context, long status)
{
    int *number = context;
    assert(*number == 3 && status == TR_WORD_MIN);
    return 0; /* Returning is always a termination failure. */
}
static long bad_status(struct tr_runtime *r, void *context)
{
    (void)r; (void)context;
    return TR_WORD_MAX + 1;
}
static int noop(void *context)
{
    (void)context;
    return 0;
}
int main(void)
{
    int one = 1, two = 2, three = 3;
    char no_nul[] = {'a', 'b', 'c', 'd'};
    char *bad_args[] = {no_nul, NULL};
    char *empty_env[] = {NULL};
    char *bad_env[] = {"NAME", NULL};
    char *overflow_env[] = {"A=1", "B=2", "C=3"};
    struct tr_startup malformed = {1, bad_args, empty_env};
    struct tr_runtime_limits short_limits = {1, 1, 4, 4};
    assert(!tr_runtime_init(&runtime, &startup, &limits));
    assert(runtime.character_cells == 38 && runtime.environment_count == 3);
    assert(!tr_runtime_atexit(&runtime, finalizer, &one));
    assert(tr_runtime_execute(&runtime, application, &two, flush, &three) == TR_RUNTIME_CALLBACK);
    assert(count == 3 && order[0] == 2 && order[1] == 1 && order[2] == 3);
    assert(runtime.status == TR_WORD_MIN && runtime.callback_result == -123);
    assert(runtime.phase == TR_RUNTIME_FINISHED && runtime.handler_count == 0);
    assert(tr_runtime_finish(&runtime, 0, NULL, NULL) == TR_RUNTIME_STATE);
    assert(tr_runtime_terminate(&runtime, NULL, NULL) == TR_RUNTIME_UNAVAILABLE);
    assert(runtime.phase == TR_RUNTIME_FINISHED);
    assert(tr_runtime_terminate(&runtime, terminated, &three) == TR_RUNTIME_TERMINATION_RETURNED);
    assert(runtime.phase == TR_RUNTIME_RETURNED && runtime.termination_result == 0);
    assert(tr_runtime_terminate(&runtime, terminated, &three) == TR_RUNTIME_STATE);
    assert(tr_runtime_init(&runtime, &malformed, &short_limits) == TR_RUNTIME_BOUNDS);
    malformed.argv = arguments;
    malformed.argc = 2;
    assert(tr_runtime_init(&runtime, &malformed, &short_limits) == TR_RUNTIME_INVALID);
    malformed.argc = 1;
    assert(tr_runtime_init(&runtime, &malformed, &limits) == TR_RUNTIME_INVALID);
    malformed = startup;
    malformed.envp = bad_env;
    assert(tr_runtime_init(&runtime, &malformed, &limits) == TR_RUNTIME_INVALID);
    malformed.envp = overflow_env;
    short_limits.arguments = 4; short_limits.environment = 2;
    short_limits.string_cells = 32; short_limits.total_cells = 128;
    assert(tr_runtime_init(&runtime, &malformed, &short_limits) == TR_RUNTIME_BOUNDS);
    short_limits = limits; short_limits.total_cells = 37;
    assert(tr_runtime_init(&runtime, &startup, &short_limits) == TR_RUNTIME_BOUNDS);
    malformed.argc = 0; malformed.argv = empty_env; malformed.envp = empty_env;
    short_limits.arguments = 0; short_limits.environment = 0;
    short_limits.string_cells = 1; short_limits.total_cells = 1;
    assert(!tr_runtime_init(&runtime, &malformed, &short_limits));
    assert(runtime.character_cells == 0 && runtime.environment_count == 0);
    short_limits.string_cells = TR_RUNTIME_STRING + 1;
    assert(tr_runtime_init(&runtime, &malformed, &short_limits) == TR_RUNTIME_INVALID);
    assert(!tr_runtime_init(&runtime, &startup, &limits));
    for (int i = 0; i < TR_RUNTIME_FINALIZERS; i++) assert(!tr_runtime_atexit(&runtime, noop, NULL));
    assert(tr_runtime_atexit(&runtime, noop, NULL) == TR_RUNTIME_BOUNDS);
    assert(!tr_runtime_finish(&runtime, TR_WORD_MAX, NULL, NULL));
    assert(runtime.status == TR_WORD_MAX);
    assert(!tr_runtime_init(&runtime, &startup, &limits));
    assert(tr_runtime_execute(&runtime, bad_status, NULL, NULL, NULL) == TR_RUNTIME_INVALID);
    assert(runtime.phase == TR_RUNTIME_RUNNING);
    assert(!tr_runtime_finish(&runtime, 1, NULL, NULL));
    puts("host runtime: bounded entry, main/env dispatch, reverse cleanup, errors and returned termination passed");
    return 0;
}
