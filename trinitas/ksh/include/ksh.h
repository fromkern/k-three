/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef TRINITAS_KSH_H
#define TRINITAS_KSH_H
#define KSH_COMMANDS 4
#define KSH_ARGS 12
#define KSH_WORD 96
#define KSH_ENV 8
#define KSH_KEY 32
#define KSH_VALUE 729
#define KSH_INPUT 8192
struct ksh_variable { char key[KSH_KEY]; char value[KSH_VALUE]; };
struct ksh_environment { struct ksh_variable variables[KSH_ENV]; int count; long status; };
struct ksh_command {
    char args[KSH_ARGS][KSH_WORD];
    int argc;
    int pipe_next;
    char input[KSH_WORD];
    char output[KSH_WORD];
    char error[KSH_WORD];
    int append;
};
struct ksh_plan { struct ksh_command commands[KSH_COMMANDS]; int count; };
struct ksh_error { int position; char message[96]; };
int ksh_env_init(struct ksh_environment *env);
const char *ksh_env_get(const struct ksh_environment *env, const char *key);
int ksh_env_set(struct ksh_environment *env, const char *key, const char *value);
int ksh_env_unset(struct ksh_environment *env, const char *key);
/* Snapshot expansion; no execution. Returns0 or -1 with a diagnostic. */
int ksh_parse(const char *text, int length, const struct ksh_environment *env,
               struct ksh_plan *plan, struct ksh_error *error);
#endif
