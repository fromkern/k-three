/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef TRINITAS_KUTILS_ENTRY_H
#define TRINITAS_KUTILS_ENTRY_H
#include "kutils_app.h"
#include "trentry.h"
struct ku_application {
    const struct ku_platform *platform;
    struct ku_workspace *workspace;
};
/* Runtime program callback; status is the actual ku_app result. */
long ku_program(struct tr_runtime *runtime, void *context);
#endif
