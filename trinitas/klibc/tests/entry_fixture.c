/* SPDX-License-Identifier: EUPL-1.2 */
/* Fixture options for a normal C ABI caller; no OS loader claim. */
#include "trentry.h"
static struct tr_runtime runtime;
static struct tr_runtime_limits limits = {4, 4, 81, 243};
static struct tr_entry_options options;
static long program(struct tr_runtime *r, void *context)
{
    const char *value = tr_runtime_getenv(r, "ENTRY");
    if (context || r->startup.argc != 2 || !value || value[0] != 't') return -10;
    if (r->startup.argv[0][0] != 'p' || r->startup.argv[1][0] != 'a') return -11;
    return 42;
}
struct tr_entry_options *fixture_options(void)
{
    options.runtime = &runtime; options.limits = &limits;
    options.program = program; options.program_context = 0;
    options.flush = 0; options.flush_context = 0;
    return &options;
}
int fixture_result(void)
{
    return runtime.phase == TR_RUNTIME_FINISHED && runtime.status == 42 ? 42 : -12;
}
