/* SPDX-License-Identifier: EUPL-1.2 */
#include "manager.h"

void km_disconnect(int i)
{
    struct km_state *s = &manager.state[i];
    if (s->events) tr_close_input(0, s->events);
    if (s->commands) tr_close_input(0, s->commands);
    s->events = s->commands = 0;
}

/* Service notifications and command replies share the same ordered stream.
 * Only the writer for this launch can acknowledge a configuration change. */
static int receive(int i, long now)
{
    struct km_state *s = &manager.state[i];
    for (int count = 0; count < 27; count++) {
        long cell;
        long n = tr_syscall(__NR_read, s->events, (long)&cell, 1);
        if (n == -KM_EAGAIN || n == -KM_EINTR) return 0;
        if (n != 1) break;
        if (cell == KC_HEARTBEAT) s->heartbeat = now;
        else if (cell == KC_SNAPSHOT)
            ki_log_write(&km_journal, now, KI_LOG_INFO, km_units[i].name, "snapshot published");
        else if ((cell >= KC_LEVEL && cell <= KC_LEVEL + 7) ||
                 (cell >= KC_JOURNAL && cell <= KC_AUTO)) return cell;
        else break;
    }
    km_disconnect(i);
    return -1;
}

void km_monitor(int i, long now)
{
    struct km_state *s = &manager.state[i];
    if (s->life.state != KI_LIFE_RUNNING || now - s->checked < 100) return;
    s->checked = now;
    if (s->events && receive(i, now))
        km_log(i, KI_LOG_WARN, "lost service channel PID", s->life.pid);
    if (manager.watchdogs && s->watchdog && s->heartbeat >= 0 &&
        now - s->heartbeat >= s->watchdog && now - s->armed >= s->watchdog) {
        km_log(i, KI_LOG_ERROR, "watchdog timeout PID", s->life.pid);
        /* Reaping drives the normal failure and restart policy. */
        if (!km_signal(i, KM_KILL)) s->heartbeat = -1;
    }
}

static const char *setting(int cell)
{
    if (cell == KC_LEVEL) return "emerg";
    if (cell == KC_LEVEL + 1) return "alert";
    if (cell == KC_LEVEL + 2) return "crit";
    if (cell == KC_LEVEL + 3) return "err";
    if (cell == KC_LEVEL + 4) return "warning";
    if (cell == KC_LEVEL + 5) return "notice";
    if (cell == KC_LEVEL + 6) return "info";
    if (cell == KC_LEVEL + 7) return "debug";
    if (cell == KC_JOURNAL) return "journal";
    if (cell == KC_CONSOLE) return "console";
    if (cell == KC_NULL) return "null";
    return "auto";
}

static int exchange(int i, int request)
{
    struct km_state *s = &manager.state[i];
    long began = km_now();
    if (!s->events || !s->commands || !km_active(i) || s->frozen)
        return km_error("expected a running service with log control");
    if (tr_syscall(__NR_write, s->commands, (long)&request, 1) != 1)
        return km_error("service control write failed");
    for (;;) {
        long now = km_now();
        int value = receive(i, now);
        if (value < 0) return km_error("service control lost");
        if (value > 0) {
            if ((request == KC_GET_LEVEL && value < KC_JOURNAL) ||
                (request == KC_GET_TARGET && value >= KC_JOURNAL)) {
                km_text(setting(value)); km_text("\n");
                return 0;
            }
            if (value == request) return 0;
            break;
        }
        if (now - began >= 1500) break;
        tr_syscall(__NR_sched_yield, 0, 0, 0);
    }
    /* Never interpret a late reply as acknowledgement of a new request. */
    km_disconnect(i);
    return km_error("service control timed out or invalid reply");
}

int km_service_control(const char *verb, int argc, const char *arg)
{
    int i, level, first, last;
    const char *value = manager.input.argv[3];
    if (same(verb, "service-watchdogs")) {
        int old = manager.watchdogs;
        if (argc == 2) km_text(manager.watchdogs ? "yes\n" : "no\n");
        else if (argc == 3 && same(arg, "no")) manager.watchdogs = 0;
        else if (argc == 3 && same(arg, "yes")) {
            if (!manager.watchdogs) {
                long now = km_now();
                for (i = 0; i < manager.count; i++)
                    if (manager.state[i].watchdog && km_active(i)) manager.state[i].armed = now;
            }
            manager.watchdogs = 1;
        } else return km_error("expected service-watchdogs [yes|no]");
        if (argc == 3 && km_save()) {
            manager.watchdogs = old;
            return 2;
        }
        return 0;
    }
    if (argc != 3 && argc != 4) return km_error("expected SERVICE [VALUE]");
    i = km_lookup(arg);
    if (i < 0) return km_error("unknown unit");
    level = same(verb, "service-log-level");
    if (argc == 3) return exchange(i, level ? KC_GET_LEVEL : KC_GET_TARGET);
    if (level && value[0] >= '0' && value[0] <= '7' && !value[1])
        return exchange(i, KC_LEVEL + value[0] - '0');
    first = level ? KC_LEVEL : KC_JOURNAL;
    last = level ? KC_LEVEL + 7 : KC_AUTO;
    for (int v = first; v <= last; v++)
        if (same(setting(v), value)) return exchange(i, v);
    return km_error(level ? "invalid service severity" : "expected journal, console, null or auto");
}

int km_list_triggers(int type, int all)
{
    for (int i = 0; i < manager.count; i++) {
        struct km_state *s = &manager.state[i];
        if (km_units[i].type != type || (!all && !km_active(i))) continue;
        km_text(km_units[i].name);
        if (!km_active(i)) km_text(s->life.state == KI_LIFE_FAILED ? " failed" : " inactive");
        else km_text(type == KM_TIMER && s->last_trigger >= 0 ? " elapsed" : " waiting");
        if (type == KM_TIMER) {
            if (km_active(i) && s->last_trigger < 0) {
                km_text(" due ms="); km_number(s->life.since + km_triggers[i].delay);
            }
        } else {
            km_text(" PathExists="); km_text(km_triggers[i].path);
        }
        if (s->last_trigger >= 0 && s->launches) {
            km_text(" last ms="); km_number(s->last_trigger);
        }
        km_text(" -> "); km_text(km_triggers[i].service); km_text(".service\n");
    }
    return 0;
}

/* Sample PathExists on activation and on subsequent absent-to-present
 * transitions. A one-shot timer stays elapsed until explicitly restarted. */
void km_poll_triggers(void)
{
    for (int j = 0; j < manager.trigger_count; j++) {
        int i = manager.triggers[j];
        int type = km_units[i].type;
        struct km_state *s = &manager.state[i];
        long now;
        if (!km_active(i)) continue;
        now = km_now();
        if (type == KM_TIMER) {
            if (s->last_trigger >= 0 || now - s->life.since < km_triggers[i].delay) continue;
        } else {
            struct tr_stat data;
            long r;
            if (s->checked >= 0 && now - s->checked < 100) continue;
            s->checked = now;
            r = tr_stat_at(TR_AT_FDCWD, km_triggers[i].path, 0, &data);
            if (r == -TR_LINUX_ENOENT || r == -TR_LINUX_ENOTDIR) {
                s->present = 0;
                continue;
            }
            if (r < 0) {
                s->life.state = KI_LIFE_FAILED;
                km_log(i, KI_LOG_WARN, "statx error", r);
                continue;
            }
            if (s->present) continue;
            s->present = 1;
        }
        s->last_trigger = now;
        s->launches++;
        if (km_start(km_lookup(km_triggers[i].service), 0)) {
            s->life.state = KI_LIFE_FAILED;
            km_log(i, KI_LOG_WARN, "activation failed at ms", now);
        } else km_log(i, KI_LOG_INFO, "triggered at ms", now);
    }
}
