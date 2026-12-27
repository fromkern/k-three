/* SPDX-License-Identifier: EUPL-1.2 */
#include "ksh_storage.h"
#include "trlinux.h"
/* Keep the bounded buffers off the process stack and all mutable storage
 * in the page-aligned, non-executable tail of the linked image. */
struct ksh_environment shell_env;
struct ksh_plan shell_plan;
struct ksh_console terminal;
struct ku_platform shell_platform;
struct ku_workspace shell_workspace;
char shell_values[KSH_ENV][KU_APP_TEXT];
char shell_line[KSH_CONSOLE_INPUT];
char shell_path[K3_PATH_MAX];
