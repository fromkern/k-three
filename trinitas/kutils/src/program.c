/* SPDX-License-Identifier: EUPL-1.2 */
#include "kutils_entry.h"
long ku_program(struct tr_runtime *runtime, void *context)
{
    struct ku_application *app = context;
    if (!runtime || !app || !app->platform || !app->workspace) return 2;
    return ku_app(runtime->startup.argc, runtime->startup.argv, runtime->startup.envp,
                   app->platform, app->workspace);
}
