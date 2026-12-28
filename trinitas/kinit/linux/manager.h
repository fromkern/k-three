/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef KINIT_LINUX_MANAGER_H
#define KINIT_LINUX_MANAGER_H
#include "config.h"
#include "lifecycle.h"
#include "logging.h"
#include "kcontrol.h"
#include "trlinux.h"
#include <asm/k3_process.h>
#include <asm/k3_console.h>

#define KM_MAX 21
#define KM_NOTIFY 3
#define KM_ETIMEDOUT 110
#define KM_ENV 16
#define KM_UNIT_TEXT 2187
#define KM_DESCRIPTION 128
#define KM_OVERRIDE ((KC_ARGS - 3) * (KC_TEXT - 1) + 1)
#define KM_PATH 96
#define KM_EINTR 4
#define KM_EAGAIN 11
#define KM_ECHILD 10
#define KM_TERM 15
#define KM_KILL 9
#define KM_STOP 19
#define KM_CONT 18
#define KM_HALT 0xCDEF0123
#define KM_POWEROFF 0x4321FEDC
#define KM_REBOOT 0x01234567
#define same(a,b) (tr_strcmp((a),(b)) == 0)

struct km_state {
    struct ki_life life;
    int enabled, masked, frozen, result;
    long launches;
};
struct km_manager {
    struct km_state state[KM_MAX];
    char path[KM_MAX][KM_PATH];
    int count, console, desktop, default_target;
    int order[KM_MAX];
    int request, response, log_console;
    long power;
    char env[KM_ENV][KC_TEXT];
    int envc;
    struct kc_request input;
    struct tr_io io;
    long began, ready;
};
extern struct km_manager manager;
extern struct ki_service km_units[], km_staging[];
extern struct ki_logger km_journal;
extern struct kc_reply km_output;
extern char km_file[6561];
extern char km_override[KM_MAX][KM_OVERRIDE];
extern char km_reload[KM_MAX][KC_TEXT], km_pending_reload[KM_MAX][KC_TEXT];
int km_hook(const char *exec, struct ki_service *hook, struct ki_config_error *err);
int km_reload_unit(int index);
extern char km_description[KM_MAX][KM_DESCRIPTION], km_pending[KM_MAX][KM_DESCRIPTION];
int km_parse(const char *path, char *text, int size, struct ki_service *unit,
             char *description, char *reload, struct ki_config_error *err);

long km_now(void);
void km_console(const char *text);
void km_log(int index, int severity, const char *event, long value);
void km_text(const char *s);
void km_number(long n);
int km_error(const char *s);
int km_read_unit(int index);
int km_edit(int index, int revert);
int km_load(int initial);
int km_link(const char *path);
int km_run(const struct kc_request *q);
int km_edge(int parent, int dependency, int required);
int km_lookup(const char *name);
int km_active(int i);
int km_plan(int root, int *selected);
int km_start(int i, int isolate);
int km_stop(int i);
int km_signal(int i, int signal);
int km_admin(const char *verb, int argc, const char *arg);
int km_info(const char *tool, int argc, const char *verb);
int km_unsupported(const char *verb);
void km_help(void);
int km_dispatch(void);
int km_power(long command);
#endif
