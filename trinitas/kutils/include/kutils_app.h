/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef TRINITAS_KUTILS_APP_H
#define TRINITAS_KUTILS_APP_H
#include "kutils.h"
#include "trklibc.h"
#define KU_APP_ARGS 32
#define KU_APP_ENV 32
#define KU_APP_TEXT 729
#define KU_APP_UNAVAILABLE 3
/* Userspace callback contract, not a Linux syscall ABI. open returns a real
 * nonnegative descriptor or negative failure. close returns0 or negative. */
typedef long (*ku_open_input)(void *context, const char *path);
typedef int (*ku_close_input)(void *context, long descriptor);
struct ku_platform {
    struct tr_io io;
    void *file_context;
    ku_open_input open_input;
    ku_close_input close_input;
};
/* argv/envp must be valid terminated pointer vectors. All operation results
 * come from callbacks; no kernel layout, trap or descriptor table is invented.
 * Status0 success,1 failure/no-match/false,2 usage/data error,3 unavailable. */
int ku_app(int argc, char **argv, char **envp,
            const struct ku_platform *platform, struct ku_workspace *workspace);
#endif
