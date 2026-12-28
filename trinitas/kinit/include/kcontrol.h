/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef KINIT_CONTROL_H
#define KINIT_CONTROL_H
#include "trklibc.h"

/* Native cells on private, inherited pipes. Only one request outstanding.
 * The console job launcher closes both capabilities before running a job. */
#define KC_SEND 10
#define KC_RECV 11
/* Two private pipes inherited only by Type=notify services. A one-cell
 * READY closes the old handshake. STREAM keeps both directions live. */
#define KC_NOTIFY 12
#define KC_NOTIFY_ENV "KINIT_NOTIFY_FD=12"
#define KC_CONFIG 13
#define KC_CONFIG_ENV "KINIT_CONFIG_FD=13"
#define KC_READY 1
#define KC_STREAM 2
#define KC_HEARTBEAT 3
#define KC_SNAPSHOT 4
#define KC_GET_LEVEL 5
#define KC_GET_TARGET 6
#define KC_LEVEL 10
#define KC_JOURNAL 20
#define KC_CONSOLE 21
#define KC_NULL 22
#define KC_AUTO 23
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
