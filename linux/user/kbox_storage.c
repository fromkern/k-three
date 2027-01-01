/* SPDX-License-Identifier: EUPL-1.2 */
#include "kutils_app.h"

/* This symbol marks the first cell of the T27X writable segment. */
struct ku_workspace kbox_workspace;

#include "ksh_storage.h"
#include "trlinux.h"
struct ksh_console terminal;
struct ksh_environment shell_env;
char shell_path[K3_PATH_MAX];

#define K3_TLS_STORAGE
#include "tls13.h"
