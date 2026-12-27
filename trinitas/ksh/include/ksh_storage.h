/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef TRINITAS_KSH_STORAGE_H
#define TRINITAS_KSH_STORAGE_H
#include "ksh.h"
#include "kutils_app.h"

#define KSH_CONSOLE_INPUT 2187
extern struct ksh_environment shell_env;
extern struct ksh_plan shell_plan;
struct ksh_console {
    struct tr_io raw;
    int after_cr;
    int interrupted;
};
extern struct ksh_console terminal;
extern struct ku_platform shell_platform;
extern struct ku_workspace shell_workspace;
extern char shell_values[KSH_ENV][KU_APP_TEXT];
extern char shell_line[KSH_CONSOLE_INPUT];
extern char shell_path[];
int ksh_refresh_pwd(void);
int ksh_cd(const struct ksh_command *cmd);
int ksh_pwd(const struct ksh_command *cmd);
int ksh_ls(const struct ksh_command *cmd);
int ksh_files(const struct ksh_command *cmd);
int ksh_path_error(const char *command, const char *path, long error);
struct tr_stat;
int ksh_long_entry(const struct tr_stat *st, const char *dir, const char *name, int slash);
#endif
