/* SPDX-License-Identifier: EUPL-1.2 */
#include "trruntime.h"
static struct tr_runtime runtime;
static struct tr_runtime_limits limits = {4, 4, 32, 128};
static char *arguments[3] = {"native", "entry", 0};
static char *environment[2] = {"HOME=/", 0};
static struct tr_startup startup = {2, arguments, environment};
static int sequence;
static int first(void *context)
{
    if (context) return -1;
    sequence = sequence * 10 + 1;
    return 0;
}
static int second(void *context)
{
    if (context) return -1;
    sequence = sequence * 10 + 2;
    return 0;
}
static int flushed(void *context)
{
    if (context) return -1;
    sequence = sequence * 10 + 3;
    return 0;
}
static long program(struct tr_runtime *r, void *context)
{
    const char *home;
    if (context || r->startup.argc != 2 || r->startup.argv[1][0] != 'e') return -1;
    home = tr_runtime_getenv(r, "HOME");
    if (!home || home[0] != '/' || home[1]) return -2;
    if (tr_runtime_atexit(r, second, 0)) return -3;
    return TR_WORD_MIN;
}
static int terminated(void *context, long status)
{
    if (context || status != TR_WORD_MIN) return -1;
    return 0;
}
int main(void)
{
    if (tr_runtime_init(&runtime, &startup, &limits)) return -1;
    if (tr_runtime_atexit(&runtime, first, 0)) return -2;
    if (tr_runtime_execute(&runtime, program, 0, flushed, 0)) return -3;
    if (sequence != 213 || runtime.status != TR_WORD_MIN) return -4;
    if (tr_runtime_terminate(&runtime, terminated, 0) != TR_RUNTIME_TERMINATION_RETURNED) return -5;
    if (runtime.phase != TR_RUNTIME_RETURNED || runtime.termination_result) return -6;
    if (tr_runtime_getenv(&runtime, "HOME")[0] != '/') return -7;
    return 42;
}
