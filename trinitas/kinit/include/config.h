/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef KINIT_CONFIG_H
#define KINIT_CONFIG_H
#define KI_MAX_SERVICES 32
#define KI_NAME_CAP 48
#define KI_EXEC_CAP 256
#define KI_ARG_CAP 64
#define KI_MAX_ARGS 12
#define KI_MAX_DEPS 8
#define KI_LINE_CAP 512
#define KI_CONFIG_CAP 8192
#define KI_T27_MAX 3812798742493L
#define KI_SIMPLE 0
#define KI_ONESHOT 1
#define KI_TARGET 2
#define KI_CONFIG_RESTART_NO 0
#define KI_CONFIG_RESTART_FAILURE 1
#define KI_CONFIG_RESTART_ALWAYS 2
#define KI_E_SYNTAX 1
#define KI_E_BOUND 2
#define KI_E_DUPLICATE 3
#define KI_E_MISSING 4
#define KI_E_CYCLE 5
struct ki_service {
    char name[KI_NAME_CAP];
    char exec[KI_EXEC_CAP];
    char args[KI_MAX_ARGS][KI_ARG_CAP];
    int argc;
    int type;
    int restart;
    int enabled; /* -1 unspecified, 0 false, +1 true */
    long restart_delay;
    long restart_limit;
    long restart_window;
    long start_timeout;
    long stop_timeout;
    char after[KI_MAX_DEPS][KI_NAME_CAP];
    char requires[KI_MAX_DEPS][KI_NAME_CAP];
    char wants[KI_MAX_DEPS][KI_NAME_CAP];
    int after_count;
    int requires_count;
    int wants_count;
};
struct ki_config_error {
    int line;
    int code;
    char message[128];
};
int ki_parse_service(const char *text, int length, struct ki_service *out,
                     struct ki_config_error *error);
int ki_service_index(const struct ki_service *services, int count, const char *name);
/* order contains indexes, dependencies first. NULL root selects Enabled=true.
 * Requires and Wants pull units regardless of Enabled. Missing Wants is ignored.
 * After only orders selected units; it never pulls units into the transaction. */
int ki_order(const struct ki_service *services, int count, const char *root,
             int *order, int *order_count, struct ki_config_error *error);
void ki_shutdown_order(int *order, int count);
#endif
