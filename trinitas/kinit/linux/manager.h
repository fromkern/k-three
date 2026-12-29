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
#define KM_TIMER 4
#define KM_PATH_UNIT 5
#define KM_TRIGGER(t) ((t) == KM_TIMER || (t) == KM_PATH_UNIT)
#define KM_SERVICE(t) ((t) != KI_TARGET && !KM_TRIGGER(t))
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
#define KM_SOFT_REBOOT (-1)
#define KM_HALT 0xCDEF0123
#define KM_POWEROFF 0x4321FEDC
#define KM_REBOOT 0x01234567
#define same(a,b) (tr_strcmp((a),(b)) == 0)

#define KM_MARK_START 1
#define KM_MARK_STOP 2
#define KM_MARK_RESTART 3
#define KM_MARK_RELOAD 4

struct km_trigger {
    char service[KI_NAME_CAP];
    char path[KM_PATH];
    long delay;
};
struct km_state {
    struct ki_life life;
    int enabled, masked, frozen, result, mark;
    long launches;
    int events, commands;
    long heartbeat, watchdog, armed, checked;
    long last_trigger;
    int present;
};
/* Zero inherits the unit file. Delay and watchdog use milliseconds + 1
 * so that an explicit zero survives a subsequent reload. */
struct km_custom {
    long restart, watchdog, burst, stop;
};
struct km_manager {
    struct km_state state[KM_MAX];
    char path[KM_MAX][KM_PATH];
    int count, console, desktop, default_target;
    int installed, persistent;
    struct km_custom custom[KM_MAX];
    int order[KM_MAX];
    int triggers[KM_MAX], trigger_count;
    int request, response, log_console;
    long power;
    char env[KM_ENV][KC_TEXT];
    int envc, watchdogs;
    struct kc_request input;
    struct tr_io io;
    long began, ready;
};
extern struct km_manager manager;
extern struct ki_service km_units[], km_staging[];
extern struct ki_logger km_journal;
extern struct kc_reply km_output;
/* Linux read/write transfer cells. Text parsing uses the narrow character
 * view, while KIP numeric fields need every trit of a native word. */
union km_buffer {
    char text[6561];
    long words[6561];
};
extern union km_buffer km_buffer;
#define km_file km_buffer.text
extern char km_override[KM_MAX][KM_OVERRIDE];
extern struct km_trigger km_pending_trigger[KM_MAX], km_triggers[KM_MAX];
int km_parse_trigger(const char *path, char *text, int size, struct ki_service *unit,
                     struct km_trigger *spec, struct ki_config_error *err);
int km_list_triggers(int type, int all);
void km_poll_triggers(void);
extern long km_pending_watchdog[KM_MAX];
extern char km_reload[KM_MAX][KC_TEXT], km_pending_reload[KM_MAX][KC_TEXT];
int km_service_control(const char *verb, int argc, const char *unit);
void km_monitor(int index, long now);
void km_disconnect(int index);
int km_hook(const char *exec, struct ki_service *hook, struct ki_config_error *err);
int km_reload_unit(int index);
extern char km_description[KM_MAX][KM_DESCRIPTION], km_pending[KM_MAX][KM_DESCRIPTION];
int km_parse(const char *path, char *text, int size, struct ki_service *unit,
             char *description, char *reload, long *watchdog, struct ki_config_error *err);

long km_now(void);
void km_console(const char *text);
void km_log(int index, int severity, const char *event, long value);
void km_text(const char *s);
void km_number(long n);
int km_error(const char *s);
int km_read_unit(int index);
int km_read(const char *path);
int km_boot_target(int i);
int km_save(void);
void km_preferences(void);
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
int km_freeze(int i, int frozen);
int km_admin(const char *verb, int argc, const char *arg);
int km_info(const char *tool, int argc, const char *verb);
int km_unsupported(const char *verb);
void km_help(void);
int km_dispatch(void);
int km_power(long command);
int km_exec_init(int restore);
int km_reexec(void);
int km_restore(void);
#endif
