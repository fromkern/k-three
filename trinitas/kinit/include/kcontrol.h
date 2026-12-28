/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef KINIT_CONTROL_H
#define KINIT_CONTROL_H
#include "trklibc.h"

/* Native cells on private, inherited pipes. Only one request outstanding.
 * The console job launcher closes both capabilities before running a job. */
#define KC_SEND 10
#define KC_RECV 11
/* A separate, one-use pipe, inherited by Type=notify services only. */
#define KC_NOTIFY 12
#define KC_NOTIFY_ENV "KINIT_NOTIFY_FD=12"
#define KC_ARGS 6
#define KC_TEXT 96
#define KC_REPLY 6558
struct kc_request {
    int argc;
    char argv[KC_ARGS][KC_TEXT];
};
struct kc_reply {
    int status, length;
    char text[KC_REPLY];
};
int kc_command(const char *word);
int kc_run(int argc, char **argv, char **envp, const struct tr_io *io);
#endif
