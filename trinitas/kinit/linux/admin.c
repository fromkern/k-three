/* SPDX-License-Identifier: EUPL-1.2 */
#include "manager.h"

static int environment(const char *verb, int argc, const char *arg)
{
    int n = 0, i, remove = same(verb, "unset-environment");
    if (same(verb, "show-environment")) {
        if (argc != 2) return km_error("unexpected arguments");
        for (i = 0; i < manager.envc; i++) {
            km_text(manager.env[i]); km_text("\n");
        }
        return 0;
    }
    if (argc != 3) return km_error("supply one environment variable");
    while (arg[n] && arg[n] != '=') {
        char c = arg[n];
        if (c != '_' && !(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') &&
            !(n && c >= '0' && c <= '9')) return km_error("invalid variable name");
        n++;
    }
    if (n == 15 && (!tr_strncmp(arg, "KINIT_NOTIFY_FD", n) || !tr_strncmp(arg, "KINIT_CONFIG_FD", n)))
        return km_error("reserved readiness descriptor");
    if (!n || (remove ? arg[n] != 0 : arg[n] != '=')) return km_error("invalid assignment");
    for (i = 0; i < manager.envc; i++)
        if (!tr_strncmp(arg, manager.env[i], n) && manager.env[i][n] == '=') break;
    if (remove) {
        if (i < manager.envc) {
            manager.envc--;
            if (i < manager.envc) tr_strcpy_checked(manager.env[i], KC_TEXT, manager.env[manager.envc]);
        }
    } else {
        if (i == KM_ENV) return km_error("environment full");
        if (tr_strcpy_checked(manager.env[i], KC_TEXT, arg)) return km_error("assignment too long");
        if (i == manager.envc) manager.envc++;
    }
    return 0;
}

static long number(const char *s)
{
    long n = 0;
    if (!*s) return -1;
    while (*s) {
        long d = *s++ - '0';
        if (d < 0 || d > 9 || n > (KI_T27_MAX - d) / 10) return -1;
        n = n * 10 + d;
    }
    return n;
}

/* Resource controllers are absent on K3. Only enforceable lifecycle
 * properties are accepted. Values here use guest milliseconds. */
static int property(int i, const char *assignment)
{
    struct ki_life_policy *p;
    long value;
    if (i < 0 || !KM_SERVICE(km_units[i].type) || i == manager.console)
        return km_error("expected a managed service");
    p = &manager.state[i].life.policy;
    struct km_custom old = manager.custom[i];
    struct ki_life_policy prior = *p;
    long watchdog = manager.state[i].watchdog, armed = manager.state[i].armed;
    if (!tr_strncmp(assignment, "Markers=", 8)) {
        const char *mark = assignment + 8;
        if (!*mark) manager.state[i].mark = 0;
        else if (same(mark, "needs-start")) manager.state[i].mark = KM_MARK_START;
        else if (same(mark, "needs-stop")) manager.state[i].mark = KM_MARK_STOP;
        else if (same(mark, "needs-restart")) manager.state[i].mark = KM_MARK_RESTART;
        else if (same(mark, "needs-reload")) manager.state[i].mark = KM_MARK_RELOAD;
        else return km_error("expected one needs-start, needs-stop, needs-restart or needs-reload marker");
        return 0;
    } else if (!tr_strncmp(assignment, "WatchdogUSec=", 13)) {
        struct km_state *state = &manager.state[i];
        value = number(assignment + 13);
        if (km_units[i].type != KM_NOTIFY || (state->life.pid && !state->events))
            return km_error("watchdog requires notify stream");
        if (value < 0 || value % 1000 || (value && value < 100000))
            return km_error("watchdog requires whole milliseconds, minimum 100 ms or zero");
        state->watchdog = value / 1000;
        if (manager.persistent) manager.custom[i].watchdog = state->watchdog + 1;
        state->armed = km_now();
    } else if (!tr_strncmp(assignment, "RestartUSec=", 12)) {
        value = number(assignment + 12);
        if (value < 0 || value % 1000) return km_error("expected whole milliseconds in usec");
        p->restart_delay = value / 1000;
        if (manager.persistent) manager.custom[i].restart = p->restart_delay + 1;
        if (p->restart_max_delay < p->restart_delay) p->restart_max_delay = p->restart_delay;
    } else if (!tr_strncmp(assignment, "StartLimitBurst=", 16)) {
        value = number(assignment + 16);
        if (value <= 0 || value > 1000000) return km_error("invalid start limit");
        p->restart_limit = value;
        if (manager.persistent) manager.custom[i].burst = value;
    } else if (!tr_strncmp(assignment, "TimeoutStopUSec=", 16)) {
        value = number(assignment + 16);
        if (value <= 0 || value % 1000) return km_error("expected positive whole milliseconds in usec");
        p->stop_timeout = value / 1000;
        if (manager.persistent) manager.custom[i].stop = p->stop_timeout;
    } else return km_error("expected Markers, WatchdogUSec, RestartUSec, TimeoutStopUSec or StartLimitBurst");
    if (km_save()) {
        *p = prior;
        manager.state[i].watchdog = watchdog;
        manager.state[i].armed = armed;
        manager.custom[i] = old;
        return 2;
    }
    return 0;
}

static int jobs(int cancel, int argc, const char *arg)
{
    long id = argc == 3 ? number(arg) : 0;
    int i, found = 0;
    if (argc > 3 || (argc == 3 && (!cancel || id <= 0))) return km_error("invalid job argument");
    for (i = 0; i < manager.count; i++) {
        struct ki_life *life = &manager.state[i].life;
        if (life->state != KI_LIFE_BACKOFF || (id && i + 1 != id)) continue;
        found++;
        if (cancel) {
            if (km_stop(i)) return 2;
        } else {
            km_number(i + 1); km_text(" restart "); km_text(km_units[i].name);
            km_text(" due ms="); km_number(life->since + life->delay); km_text("\n");
        }
    }
    if (id && !found) return km_error("no such job");
    return 0;
}

static int dependencies(int i)
{
    int j, selected[KM_MAX];
    if (km_plan(i, selected)) return 2;
    for (j = 0; j < manager.count; j++) {
        int k = manager.order[j];
        if (!selected[k]) continue;
        km_text(km_units[k].name);
        if (KM_SERVICE(km_units[k].type)) km_text(".service");
        km_text("\n");
    }
    return 0;
}

static int logging(const char *verb, int argc, const char *arg)
{
    int level = km_journal.threshold;
    if (argc > 3) return km_error("unexpected arguments");
    if (same(verb, "log-target")) {
        int old = manager.log_console;
        if (argc == 2) km_text(manager.log_console ? "journal+console\n" : "journal\n");
        else if (same(arg, "journal+console")) manager.log_console = 1;
        else if (same(arg, "journal")) manager.log_console = 0;
        else return km_error("expected journal or journal+console");
        if (argc == 3 && km_save()) {
            manager.log_console = old;
            return 2;
        }
        return 0;
    }
    if (argc == 2) {
        km_text(level == KI_LOG_DEBUG ? "debug\n" : level == KI_LOG_INFO ? "info\n" :
                level == KI_LOG_WARN ? "warning\n" : "err\n");
    } else if (same(arg, "debug")) km_journal.threshold = KI_LOG_DEBUG;
    else if (same(arg, "info")) km_journal.threshold = KI_LOG_INFO;
    else if (same(arg, "warning")) km_journal.threshold = KI_LOG_WARN;
    else if (same(arg, "err")) km_journal.threshold = KI_LOG_ERROR;
    else return km_error("expected debug, info, warning or err");
    if (argc == 3 && km_save()) {
        km_journal.threshold = level;
        return 2;
    }
    return 0;
}

static int state_of_system(const char *verb)
{
    int failed = 0, pending = 0, i;
    for (i = 0; i < manager.count; i++) {
        int state = manager.state[i].life.state;
        if (state == KI_LIFE_FAILED) failed++;
        if (state == KI_LIFE_BACKOFF || state == KI_LIFE_STARTING) pending++;
    }
    if (same(verb, "list-machines")) {
        struct tr_utsname u;
        if (tr_uname(&u)) return km_error("uname failed");
        km_text(u.nodename); km_text(" host "); km_text(u.machine); km_text(" ");
        km_text(failed ? "degraded" : pending ? "starting" : "running");
        km_text(" units="); km_number(manager.count);
        km_text(" failed="); km_number(failed); km_text("\n");
        return 0;
    }
    if (same(verb, "is-failed")) {
        km_text(failed ? "failed\n" : "no failed units\n");
        return !failed;
    }
    if (same(verb, "show")) {
        km_text("Manager=kinit\nPID="); km_number(tr_getpid());
        km_text("\nNUnits="); km_number(manager.count);
        km_text("\nNFailedUnits="); km_number(failed);
        km_text("\nSystemState=");
    }
    km_text(failed ? "degraded\n" : pending ? "starting\n" : "running\n");
    return same(verb, "show") ? 0 : (failed || pending);
}

int km_admin(const char *verb, int argc, const char *arg)
{
    int i;
    if (same(verb, "service-log-level") || same(verb, "service-log-target") ||
        same(verb, "service-watchdogs")) return km_service_control(verb, argc, arg);
    if (same(verb, "set-property") && argc == 4)
        return property(km_lookup(arg), manager.input.argv[3]);
    if (same(verb, "show-environment") || same(verb, "set-environment") ||
        same(verb, "import-environment") || same(verb, "unset-environment"))
        return environment(verb, argc, arg);
    if (same(verb, "list-jobs") || same(verb, "cancel"))
        return jobs(same(verb, "cancel"), argc, arg);
    if (same(verb, "list-dependencies") && argc <= 3)
        return dependencies(argc == 2 ? manager.default_target : km_lookup(arg));
    if (same(verb, "log-target") || same(verb, "log-level")) return logging(verb, argc, arg);
    if (same(verb, "whoami") && argc <= 3) {
        long pid = argc == 2 ? manager.state[manager.console].life.pid : number(arg);
        if (pid > 0) for (i = 0; i < manager.count; i++)
            if (manager.state[i].life.pid == pid) {
                km_text(km_units[i].name); km_text(".service\n"); return 0;
            }
        return km_error("not a supervised main PID");
    }
    if (argc == 2 && (same(verb, "list-machines") || same(verb, "is-system-running") || same(verb, "show") || same(verb, "is-failed")))
        return state_of_system(verb);
    if (argc == 2 && same(verb, "preset-all")) {
        int old[KM_MAX];
        for (i = 0; i < manager.count; i++) old[i] = manager.state[i].enabled;
        for (i = 0; i < manager.count; i++)
            if (i != manager.console && km_units[i].type != KI_TARGET && !manager.state[i].masked)
                manager.state[i].enabled = km_units[i].enabled == 1;
        if (km_save()) {
            for (i = 0; i < manager.count; i++) manager.state[i].enabled = old[i];
            return 2;
        }
        return 0;
    }
    if (argc <= 3 && same(verb, "reset-failed")) {
        int index = argc == 2 ? -1 : km_lookup(arg);
        if (argc == 3 && index < 0) return km_error("unknown unit");
        for (i = 0; i < manager.count; i++) {
            struct ki_life *life = &manager.state[i].life;
            if (index >= 0 && index != i) continue;
            life->starts = life->failures = 0;
            life->window_since = km_now();
            if (life->state == KI_LIFE_FAILED) {
                life->state = KI_LIFE_INACTIVE;
                life->last_result = 0;
                manager.state[i].result = 0;
            }
        }
        return 0;
    }
    return -1;
}

int km_info(const char *tool, int argc, const char *verb)
{
    if (same(tool, "kanalyze")) {
        if (argc == 2 && same(verb, "verify")) return km_load(2);
        if (argc > 2 || (argc == 2 && !same(verb, "time"))) return km_error("expected time or verify");
        km_text("kinit entered at "); km_number(manager.began);
        km_text(" ms, default target reached at "); km_number(manager.ready);
        km_text(" ms, userspace "); km_number(manager.ready - manager.began); km_text(" ms\n");
        return 0;
    }
    if (same(tool, "khostctl")) {
        struct tr_utsname u;
        if (argc > 2 || (argc == 2 && !same(verb, "status") && !same(verb, "hostname")))
            return km_error("hostname changes require sethostname");
        if (tr_uname(&u)) return km_error("uname failed");
        if (argc == 2 && same(verb, "hostname")) { km_text(u.nodename); km_text("\n"); return 0; }
        km_text("Hostname: "); km_text(u.nodename); km_text("\nKernel: ");
        km_text(u.sysname); km_text(" "); km_text(u.release);
        km_text("\nArchitecture: "); km_text(u.machine); km_text("\n");
        return 0;
    }
    if (same(tool, "ktimectl")) {
        struct km_time { long low, high, ns; } now;
        if (argc > 2 || (argc == 2 && !same(verb, "status"))) return km_error("only status available");
        if (tr_syscall(__NR_clock_gettime, 0, (long)&now, 0) || now.high)
            return km_error("realtime unavailable or outside display range");
        km_text("Realtime (epoch seconds): "); km_number(now.low);
        km_text("\nNanoseconds: "); km_number(now.ns);
        km_text("\nMonotonic (ms): "); km_number(km_now()); km_text("\n");
        return 0;
    }
    return -1;
}

/* A missing Linux subsystem is an error, never an empty successful list. */
int km_unsupported(const char *verb)
{
    if (same(verb, "list-automounts")) return km_error("no automount provider");
    if (same(verb, "list-sockets")) return km_error("no socket activation provider");
    if (same(verb, "bind") || same(verb, "mount-image") || same(verb, "switch-root"))
        return km_error("mount and root switching unavailable");
    if (same(verb, "sleep") || same(verb, "suspend") || same(verb, "hibernate") ||
        same(verb, "hybrid-sleep") || same(verb, "suspend-then-hibernate"))
        return km_error("K3 has no sleep or hibernation backend");
    if (same(verb, "kexec")) return km_error("K3 has no kernel replacement syscall");
    return -1;
}

void km_help(void)
{
    km_text("Trinitas kinit | kctl [--now] VERB [UNIT]\n"
            "list failed dependencies | list-units list-unit-files list-dependencies list-jobs cancel whoami\n"
            "list-machines list-timers list-paths\n"
            "status show cat is-active is-failed is-enabled is-system-running\n"
            "start stop restart reload try-restart reload-or-restart try-reload-or-restart\n"
            "kill freeze thaw reset-failed enable disable reenable preset preset-all\n"
            "mask unmask link edit revert add-wants add-requires daemon-reload daemon-reexec set-property enqueue-marked clean\n"
            "get-default set-default default isolate rescue emergency\n"
            "show-environment set-environment unset-environment import-environment\n"
            "service-log-level service-log-target service-watchdogs\n"
            "log-level log-target logs halt poweroff reboot soft-reboot exit\n"
            "journalctl [-u UNIT] | klog < FILE | kanalyze [time|verify]\n"
            "krun --unit=NAME /path [args] | khostctl | ktimectl | shutdown\n");
}
