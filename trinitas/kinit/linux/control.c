/* SPDX-License-Identifier: EUPL-1.2 */
#include "manager.h"

void km_text(const char *s)
{
    long n = tr_strlen(s);
    if (n > KC_REPLY - km_output.length) {
        km_output.length = KC_REPLY + 1;
        return;
    }
    tr_memcpy(km_output.text + km_output.length, s, n);
    km_output.length += n;
}

void km_number(long n)
{
    char digits[27];
    if (tr_format_long(n, digits, sizeof(digits)) >= 0) km_text(digits);
}

int km_error(const char *s)
{
    km_text("kinit: "); km_text(s); km_text("\n");
    return 2;
}

static const char *active_state(int i)
{
    int s = manager.state[i].life.state;
    if (km_active(i)) return "active";
    if (s == KI_LIFE_STARTING || s == KI_LIFE_BACKOFF) return "activating";
    if (s == KI_LIFE_STOPPING) return "deactivating";
    if (s == KI_LIFE_FAILED) return "failed";
    return "inactive";
}

static const char *file_state(int i)
{
    if (manager.state[i].masked) return "masked";
    if (!manager.path[i][0]) return "transient";
    if (km_units[i].type == KI_TARGET || i == manager.console) return "static";
    return manager.state[i].enabled ? "enabled" : "disabled";
}

static void name(int i)
{
    km_text(km_units[i].name);
    if (KM_SERVICE(km_units[i].type)) km_text(".service");
}

static void status(int i, int detailed)
{
    struct km_state *u = &manager.state[i];
    if (detailed) {
        km_text("Id="); name(i);
        km_text("\nDescription="); km_text(km_description[i]);
        km_text("\nActiveState="); km_text(active_state(i));
        km_text("\nUnitFileState="); km_text(file_state(i));
        km_text("\nMainPID="); km_number(u->life.pid);
        km_text("\nExecMainStatus="); km_number(u->result);
        km_text("\nLaunches="); km_number(u->launches);
        km_text("\nMarkers=");
        if (u->mark == KM_MARK_START) km_text("needs-start");
        if (u->mark == KM_MARK_STOP) km_text("needs-stop");
        if (u->mark == KM_MARK_RESTART) km_text("needs-restart");
        if (u->mark == KM_MARK_RELOAD) km_text("needs-reload");
        if (KM_TRIGGER(km_units[i].type)) {
            km_text("\nTriggers="); km_text(km_triggers[i].service); km_text(".service");
            km_text("\nLastTriggerMS="); km_number(u->last_trigger);
        }
        if (KM_SERVICE(km_units[i].type)) {
            km_text("\nWatchdogMS="); km_number(u->watchdog);
            km_text("\nWatchdogLastPingMS="); km_number(u->heartbeat);
            km_text("\nStartLimitBurst="); km_number(u->life.policy.restart_limit);
            km_text("\nRestartDelayMS="); km_number(u->life.policy.restart_delay);
            km_text("\nTimeoutStopMS="); km_number(u->life.policy.stop_timeout);
        }
        km_text("\nFragmentPath="); km_text(manager.path[i]);
        if (km_override[i][0]) km_text("\nRuntimeOverride=yes");
        km_text("\nExecStart="); km_text(km_units[i].exec);
        if (km_reload[i][0]) { km_text("\nExecReload="); km_text(km_reload[i]); }
    } else {
        name(i); km_text(" "); km_text(active_state(i));
        if (u->life.pid) { km_text(" PID="); km_number(u->life.pid); }
        if (u->frozen) km_text(" stopped");
        if (u->result) { km_text(" result="); km_number(u->result); }
    }
    km_text("\n");
}

static int journal(const char *filter)
{
    int i, unit = -1;
    if (filter && !same(filter, "kinit")) {
        unit = km_lookup(filter);
        if (unit < 0) return km_error("unknown unit");
        filter = km_units[unit].name;
    }
    for (i = 0; i < km_journal.count; i++) {
        const struct ki_log_record *r = ki_log_get(&km_journal, i);
        if (filter && !same(r->service, filter)) continue;
        km_number(r->time_ms); km_text(" "); km_text(r->service);
        km_text(": "); km_text(r->message); km_text("\n");
    }
    return 0;
}

static int unit_action(const char *verb, int i)
{
    struct km_state *state = &manager.state[i];
    if (same(verb, "status")) { status(i, 0); return km_active(i) ? 0 : 3; }
    if (same(verb, "show")) { status(i, 1); return 0; }
    if (same(verb, "cat")) {
        if (!manager.path[i][0]) return km_error("no unit file for a transient service");
        if (km_read_unit(i) < 0) return km_error("cannot read unit");
        km_text(km_file); return 0;
    }
    if (same(verb, "is-active") || same(verb, "is-failed")) {
        km_text(active_state(i)); km_text("\n");
        return same(verb, "is-active") ? (km_active(i) ? 0 : 3) :
               (state->life.state == KI_LIFE_FAILED ? 0 : 1);
    }
    if (same(verb, "is-enabled")) {
        km_text(file_state(i)); km_text("\n");
        return same(file_state(i), "disabled") || state->masked;
    }
    if (same(verb, "clean")) {
        long r;
        if (!same(km_units[i].name, "kstatd") || !same(km_units[i].exec, "/bin/kbox kstatd"))
            return km_error("unit has no managed files");
        if (state->life.pid || state->life.state == KI_LIFE_BACKOFF)
            return km_error("stop service before cleaning");
        r = tr_unlink("/run/kstat.new");
        if (r && r != -TR_LINUX_ENOENT) return km_error("cannot remove temporary snapshot");
        r = tr_unlink("/run/kstat");
        if (r && r != -TR_LINUX_ENOENT) return km_error("cannot remove snapshot");
        return 0;
    }
    if (same(verb, "start")) return km_start(i, 0);
    if (same(verb, "stop")) return km_stop(i);
    if (same(verb, "reload")) return km_reload_unit(i);
    if (same(verb, "restart") || same(verb, "try-restart") ||
        same(verb, "reload-or-restart") || same(verb, "try-reload-or-restart")) {
        if (state->masked) return km_error("unit masked");
        if (!tr_strncmp(verb, "try-", 4) && !km_active(i)) return 0;
        if (km_active(i) && km_reload[i][0] &&
            (same(verb, "reload-or-restart") || same(verb, "try-reload-or-restart")))
            return km_reload_unit(i);
        if (km_stop(i)) return 2;
        return km_start(i, 0);
    }
    if (same(verb, "isolate") || same(verb, "set-default")) {
        if (!km_boot_target(i) || state->masked)
            return km_error("not an available boot target");
        if (same(verb, "isolate")) return km_start(i, 1);
        int old = manager.default_target;
        manager.default_target = i;
        if (km_save()) {
            manager.default_target = old;
            return 2;
        }
        return 0;
    }
    if (i == manager.console) return km_error("control console is protected");
    if (same(verb, "kill") || same(verb, "freeze") || same(verb, "thaw")) {
        if (!same(verb, "kill")) return km_freeze(i, same(verb, "freeze"));
        if (km_signal(i, KM_TERM)) return km_error("cannot signal process group");
        return 0;
    }
    if (same(verb, "mask") || same(verb, "unmask")) {
        int old = state->masked;
        state->masked = same(verb, "mask");
        if (km_save()) {
            state->masked = old;
            return 2;
        }
        return 0;
    }
    if (same(verb, "enable") || same(verb, "disable") ||
        same(verb, "reenable") || same(verb, "preset")) {
        if (km_units[i].type == KI_TARGET || !manager.path[i][0] || state->masked) return km_error("unit static or masked");
        int old = state->enabled;
        state->enabled = same(verb, "preset") ? km_units[i].enabled == 1 : !same(verb, "disable");
        if (km_save()) {
            state->enabled = old;
            return 2;
        }
        return 0;
    }
    return km_error("unsupported unit operation");
}

/* Markers describe independent requests. Stop dependents first, then
 * activate dependencies first. Keep failed and unattempted work marked. */
static int enqueue_marked(void)
{
    int pass, at;
    for (pass = 0; pass < 2; pass++) {
        for (at = 0; at < manager.count; at++) {
            int i = manager.order[pass ? at : manager.count - 1 - at];
            int mark = manager.state[i].mark;
            const char *verb;
            if (!mark || (pass ? mark == KM_MARK_STOP : mark != KM_MARK_STOP)) continue;
            if (mark == KM_MARK_STOP) verb = "stop";
            else if (mark == KM_MARK_START) verb = "start";
            else if (mark == KM_MARK_RESTART) verb = "try-restart";
            else verb = "try-reload-or-restart";
            if (unit_action(verb, i)) return 2;
            manager.state[i].mark = 0;
        }
    }
    return 0;
}

int km_dispatch(void)
{
    struct kc_request *q = &manager.input;
    int argc = q->argc, i;
    const char *tool = q->argv[0], *verb = q->argv[1], *arg = q->argv[2];
    if (argc < 1 || argc > KC_ARGS) return km_error("invalid request");
    for (i = 0; i < argc; i++)
        if (tr_strnlen(q->argv[i], KC_TEXT) >= KC_TEXT) return km_error("invalid argument");
    if (same(tool, "krun")) return km_run(q);
    if (same(tool, "klog") && argc == 2) {
        if (ki_log_write(&km_journal, km_now(), KI_LOG_INFO, "console", verb) < 0)
            return km_error("invalid journal line");
        return 0;
    }
    i = km_info(tool, argc, verb);
    if (i >= 0) return i;
    if (same(tool, "journalctl")) {
        if (argc == 1 || (argc == 2 && same(verb, "-b"))) return journal(0);
        if (argc == 3 && (same(verb, "-u") || same(verb, "--unit"))) return journal(arg);
        return km_error("usage: journalctl [-b | -u UNIT]");
    }
    if (same(tool, "shutdown")) {
        if (argc == 2 && same(verb, "now")) manager.power = KM_POWEROFF;
        else if (argc == 3 && same(arg, "now") && same(verb, "-r")) manager.power = KM_REBOOT;
        else if (argc == 3 && same(arg, "now") && same(verb, "-H")) manager.power = KM_HALT;
        else if (argc == 3 && same(arg, "now") && (same(verb, "-P") || same(verb, "-h")))
            manager.power = KM_POWEROFF;
        else return km_error("usage: shutdown [-r|-H|-P|-h] now");
        return 0;
    }
    if (same(tool, "kctl")) {
        if (argc == 1) { verb = "list-units"; argc = 2; }
        if (same(verb, "list")) verb = "list-units";
        if (same(verb, "dependencies")) verb = "list-dependencies";
        if (same(verb, "reload") && argc == 2) verb = "daemon-reload";
        if (same(verb, "failed")) verb = "--failed";
    } else if (argc == 1 && (same(tool, "halt") || same(tool, "poweroff") || same(tool, "reboot"))) {
        verb = tool; argc = 2;
    } else return km_error("unsupported command");
    if ((argc == 2 && same(verb, "--failed")) ||
        (argc == 3 && same(verb, "list-units") && same(arg, "--failed"))) {
        for (i = 0; i < manager.count; i++)
            if (manager.state[i].life.state == KI_LIFE_FAILED) status(i, 0);
        return 0;
    }
    if (argc == 4 && (same(verb, "--quiet") || same(arg, "--quiet") || same(q->argv[3], "--quiet"))) {
        const char *operation = same(verb, "--quiet") ? arg : verb;
        const char *target = same(q->argv[3], "--quiet") ? arg : q->argv[3];
        int result;
        if (!same(operation, "is-active") && !same(operation, "is-failed") &&
            !same(operation, "is-enabled")) return km_error("--quiet requires a unit state query");
        i = km_lookup(target);
        if (i < 0) return 4;
        result = unit_action(operation, i);
        km_output.length = 0;
        return result;
    }
    if (argc == 2 && (same(verb, "--help") || same(verb, "help") || same(verb, "-h"))) {
        km_help(); return 0;
    }
    if (argc == 2 && same(verb, "--version")) { km_text("Trinitas kinit T27\n"); return 0; }
    if (argc == KC_ARGS && same(verb, "edit")) return km_edit(km_lookup(arg), 0);
    if (argc == 3 && same(verb, "revert")) return km_edit(km_lookup(arg), 1);
    if (argc == 3 && same(verb, "link")) return km_link(arg);
    if (argc == 4 && (same(verb, "add-wants") || same(verb, "add-requires")))
        return km_edge(km_lookup(arg), km_lookup(q->argv[3]), same(verb, "add-requires"));
    if (argc == 4 && (same(verb, "--now") || same(arg, "--now") || same(q->argv[3], "--now"))) {
        const char *operation = same(verb, "--now") ? arg : verb;
        const char *target = same(q->argv[3], "--now") ? arg : q->argv[3];
        int result;
        if (!same(operation, "enable") && !same(operation, "disable") && !same(operation, "mask") &&
            !same(operation, "reenable")) return km_error("--now requires enable, reenable, disable or mask");
        i = km_lookup(target);
        if (i < 0) return km_error("unknown unit");
        result = unit_action(operation, i);
        if (result) return result;
        return same(operation, "enable") || same(operation, "reenable") ? km_start(i, 0) : km_stop(i);
    }
    if (same(verb, "list-timers") || same(verb, "list-paths")) {
        if (argc != 2 && !(argc == 3 && same(arg, "--all"))) return km_error("expected [--all]");
        return km_list_triggers(same(verb, "list-timers") ? KM_TIMER : KM_PATH_UNIT, argc == 3);
    }
    i = km_unsupported(verb);
    if (i >= 0) return i;
    i = km_admin(verb, argc, arg);
    if (i >= 0) return i;
    if (same(verb, "logs") && argc <= 3) return journal(argc == 3 ? arg : 0);
    if (argc == 2) {
        if (same(verb, "status") || same(verb, "list-units") || same(verb, "list-unit-files")) {
            for (i = 0; i < manager.count; i++) {
                if (same(verb, "list-unit-files")) {
                    name(i); km_text(" "); km_text(file_state(i)); km_text("\n");
                } else status(i, 0);
            }
            return 0;
        }
        if (same(verb, "get-default")) { name(manager.default_target); km_text("\n"); return 0; }
        if (same(verb, "default")) return km_start(manager.default_target, 1);
        if (same(verb, "rescue")) return km_start(km_lookup("rescue.target"), 1);
        if (same(verb, "emergency")) return km_start(km_lookup("emergency.target"), 1);
        if (same(verb, "enqueue-marked")) return enqueue_marked();
        /* This is the system manager, never a per-user manager. */
        if (same(verb, "exit")) { manager.power = KM_POWEROFF; return 0; }
        if (same(verb, "daemon-reexec")) return km_reexec();
        if (same(verb, "soft-reboot")) { manager.power = KM_SOFT_REBOOT; return 0; }
        if (same(verb, "daemon-reload")) return km_load(0);
        if (same(verb, "reboot") || same(verb, "poweroff") || same(verb, "halt")) {
            manager.power = same(verb, "reboot") ? KM_REBOOT : same(verb, "halt") ? KM_HALT : KM_POWEROFF;
            return 0;
        }
    }
    if (argc != 3) return km_error("unsupported command or arguments");
    i = km_lookup(arg);
    if (i < 0) return km_error("unknown unit");
    return unit_action(verb, i);
}
