/* SPDX-License-Identifier: EUPL-1.2 */
#include "manager.h"

int km_read(const char *path)
{
    long fd = tr_open(path, TR_O_NOFOLLOW, 0);
    long n = 0, got;
    if (fd < 0) return -1;
    do {
        got = tr_syscall(__NR_read, fd, (long)(km_file + n), sizeof(km_file) - n);
        if (got == -KM_EINTR) continue;
        if (got > 0) n += got;
    } while (got && (got > 0 || got == -KM_EINTR) && n < (long)sizeof(km_file));
    tr_close_input(0, fd);
    if (got < 0 || n >= (long)sizeof(km_file)) return -1;
    km_file[n] = 0;
    return n;
}

int km_read_unit(int index)
{
    const char *override = km_override[index];
    if (!*override) return km_read(manager.path[index]);
    if (tr_strcpy_checked(km_file, sizeof(km_file), override)) return -1;
    return tr_strlen(km_file);
}

/* The installed file remains immutable. Only publish an override if the
 * complete graph validates. A rejected edit also preserves the prior text. */
int km_edit(int i, int revert)
{
    char saved[KM_OVERRIDE];
    char *dest;
    int n = 0, j;
    if (i < 0 || i == manager.console || !manager.path[i][0])
        return km_error("expected an installed, non-console unit");
    dest = km_override[i];
    tr_strcpy_checked(saved, sizeof(saved), dest);
    if (!revert) {
        for (j = 3; j < KC_ARGS; j++) {
            int count = tr_strlen(manager.input.argv[j]);
            tr_memcpy(dest + n, manager.input.argv[j], count);
            n += count;
        }
        if (!n) return km_error("empty override");
    }
    dest[n] = 0;
    if (!km_load(0)) {
        if (!km_save()) return 0;
        tr_strcpy_checked(dest, KM_OVERRIDE, saved);
        km_load(0);
        return 2;
    }
    tr_strcpy_checked(dest, KM_OVERRIDE, saved);
    return 2;
}

static int catalog(void)
{
    int n = km_read("/etc/kinit/units");
    int at = 0;
    while (at < n) {
        int first = at;
        while (at < n && km_file[at] != '\n') at++;
        if (at == first || at == n || manager.count >= KM_MAX) return -1;
        km_file[at++] = 0;
        if (tr_strcpy_checked(manager.path[manager.count], KM_PATH, km_file + first))
            return -1;
        manager.count++;
    }
    return manager.count ? 0 : -1;
}

int km_lookup(const char *name)
{
    char shortname[KI_NAME_CAP];
    long n = tr_strlen(name);
    int i = ki_service_index(km_units, manager.count, name);
    if (i >= 0) return i;
    if (n <= 8 || n - 8 >= KI_NAME_CAP || !same(name + n - 8, ".service")) return -1;
    tr_memcpy(shortname, name, n - 8);
    shortname[n - 8] = 0;
    i = ki_service_index(km_units, manager.count, shortname);
    return i >= 0 && KM_SERVICE(km_units[i].type) ? i : -1;
}

static int policy(struct ki_life *life, const struct ki_service *unit)
{
    struct ki_life_policy p;
    p.mode = unit->type == KI_ONESHOT ? KI_MODE_ONESHOT :
             unit->type == KM_NOTIFY ? KI_MODE_NOTIFY : KI_MODE_SIMPLE;
    p.restart = unit->restart == KI_CONFIG_RESTART_ALWAYS ? KI_RESTART_ALWAYS :
                unit->restart == KI_CONFIG_RESTART_FAILURE ? KI_RESTART_FAILURE : KI_RESTART_NO;
    p.restart_delay = unit->restart_delay;
    p.restart_max_delay = p.restart_delay > 30000 ? p.restart_delay : 30000;
    p.restart_window = unit->restart_window;
    p.restart_limit = unit->restart_limit;
    p.start_timeout = unit->start_timeout;
    p.stop_timeout = unit->stop_timeout;
    return ki_life_init(life, &p);
}

/* Validate a complete alternate graph before replacing any live policy.
 * Reload never changes the identity or type of a supervised PID. */
int km_load(int initial)
{
    struct ki_config_error error;
    struct ki_life checked;
    int i, count, order[KM_MAX], defaults[KM_MAX];
    int console, desktop, target;
    if (initial == 1 && catalog()) return km_error("invalid unit catalog");
    for (i = 0; i < manager.count; i++) {
        struct ki_service *unit = &km_staging[i];
        int n;
        if (!manager.path[i][0]) {
            *unit = km_units[i];
            defaults[i] = unit->enabled;
            unit->enabled = 1;
            continue;
        }
        n = km_read_unit(i);
        if (n < 0) return km_error(manager.path[i]);
        int parsed = km_parse_trigger(manager.path[i], km_file, n, unit, &km_pending_trigger[i], &error);
        if (parsed > 0) {
            km_pending[i][0] = km_pending_reload[i][0] = 0;
            km_pending_watchdog[i] = 0;
        } else if (parsed < 0 || km_parse(manager.path[i], km_file, n, unit, km_pending[i],
                                         km_pending_reload[i], &km_pending_watchdog[i], &error)) {
            km_text(manager.path[i]); km_text(":"); km_number(error.line); km_text(" ");
            return km_error(error.message);
        }
        if (initial != 1 && km_units[i].name[0] && (!same(unit->name, km_units[i].name) ||
                         unit->type != km_units[i].type))
            return km_error("cannot change unit identity during reload");
        if (km_pending_watchdog[i] && manager.state[i].life.pid && !manager.state[i].events)
            return km_error("active service lacks watchdog channel");
        struct km_custom *custom = &manager.custom[i];
        if ((custom->watchdog && unit->type != KM_NOTIFY) ||
            ((custom->restart || custom->burst || custom->stop) && !KM_SERVICE(unit->type)))
            return km_error("invalid saved service properties");
        if (policy(&checked, unit)) return km_error("invalid restart policy");
        defaults[i] = unit->enabled;
        unit->enabled = 1;
    }
    if (ki_order(km_staging, manager.count, 0, order, &count, &error))
        return km_error(error.message);
    console = ki_service_index(km_staging, count, "console");
    desktop = ki_service_index(km_staging, count, "kwm");
    target = ki_service_index(km_staging, count, "multi-user.target");
    if (console < 0 || desktop < 0 || target < 0 ||
        !same(km_staging[console].exec, "/bin/ksh") ||
        km_staging[console].type != KI_SIMPLE ||
        km_staging[console].restart != KI_CONFIG_RESTART_ALWAYS ||
        km_staging[target].type != KI_TARGET)
        return km_error("missing required boot or console policy");
    for (i = 0; i < count; i++) {
        if (!KM_TRIGGER(km_staging[i].type)) continue;
        struct km_trigger *spec = &km_pending_trigger[i];
        struct km_trigger *old = &km_triggers[i];
        int dep = ki_service_index(km_staging, count, spec->service);
        if (dep < 0 || dep == console || !KM_SERVICE(km_staging[dep].type))
            return km_error("trigger requires a known non-console service");
        if (km_active(i) && (!same(spec->service, old->service) || !same(spec->path, old->path) ||
                             spec->delay != old->delay))
            return km_error("stop trigger before changing it");
    }
    if (initial == 2) return 0;
    manager.trigger_count = 0;
    manager.console = console;
    manager.desktop = desktop;
    if (initial) manager.default_target = target;
    for (i = 0; i < count; i++) {
        struct km_state *state = &manager.state[i];
        struct ki_service *unit = &km_units[i];
        manager.order[i] = order[i];
        if (manager.path[i][0]) {
            if (KM_TRIGGER(km_staging[i].type)) {
                manager.triggers[manager.trigger_count++] = i;
                km_triggers[i] = km_pending_trigger[i];
            }
            state->watchdog = km_pending_watchdog[i];
            tr_strcpy_checked(km_description[i], KM_DESCRIPTION, km_pending[i]);
            tr_strcpy_checked(km_reload[i], KC_TEXT, km_pending_reload[i]);
        }
        *unit = km_staging[i];
        unit->enabled = defaults[i];
        policy(&checked, unit);
        struct km_custom *c = &manager.custom[i];
        if (c->restart) {
            checked.policy.restart_delay = c->restart - 1;
            if (checked.policy.restart_max_delay < checked.policy.restart_delay)
                checked.policy.restart_max_delay = checked.policy.restart_delay;
        }
        if (c->stop) checked.policy.stop_timeout = c->stop;
        if (c->burst) checked.policy.restart_limit = c->burst;
        if (c->watchdog) state->watchdog = c->watchdog - 1;
        if (initial || !state->life.policy.stop_timeout) {
            state->life = checked;
            state->enabled = unit->enabled == 1;
        } else {
            state->life.policy = checked.policy;
        }
    }
    return 0;
}

/* A transient service owns copied argv cells, never shell source text. */
int km_run(const struct kc_request *q)
{
    struct ki_config_error error;
    int count = manager.count, i, n, order[KM_MAX];
    struct ki_service *unit;
    struct km_state *state;
    const char *unit_name;
    if (count == KM_MAX) return km_error("unit table full");
    if (q->argc < 3 || tr_strncmp(q->argv[1], "--unit=", 7) || q->argv[2][0] != '/')
        return km_error("usage: krun --unit=NAME /path [args]");
    unit_name = q->argv[1] + 7;
    if (!*unit_name || km_lookup(unit_name) >= 0 || tr_strlen(unit_name) >= KI_NAME_CAP)
        return km_error("invalid or duplicate unit");
    for (i = 0; unit_name[i]; i++) {
        char c = unit_name[i];
        if (!(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') &&
            !(c >= '0' && c <= '9') && c != '_' && (c != '-' || !i))
            return km_error("expected a bare service name");
    }
    unit = &km_units[count];
    state = &manager.state[count];
    tr_memset((char *)unit, 0, sizeof(*unit));
    tr_strcpy_checked(unit->name, KI_NAME_CAP, unit_name);
    unit->argc = q->argc - 2;
    unit->type = KI_SIMPLE;
    unit->restart_limit = 5;
    unit->restart_window = 10000;
    unit->stop_timeout = 10000;
    unit->start_timeout = 30000;
    n = 0;
    for (i = 0; i < unit->argc; i++) {
        const char *value = q->argv[i + 2];
        long length = tr_strlen(value);
        if (tr_strcpy_checked(unit->args[i], KI_ARG_CAP, value) || n + length + 1 >= KI_EXEC_CAP)
            return km_error("transient command too long");
        if (i) unit->exec[n++] = ' ';
        tr_memcpy(unit->exec + n, value, length);
        n += length;
    }
    unit->exec[n] = 0;
    if (policy(&state->life, unit)) return km_error("invalid transient policy");
    unit->enabled = 1;
    for (i = 0; i < count; i++) km_staging[i] = km_units[i];
    km_staging[count] = *unit;
    for (i = 0; i <= count; i++) km_staging[i].enabled = 1;
    if (ki_order(km_staging, count + 1, 0, order, &n, &error)) return km_error(error.message);
    for (i = 0; i < n; i++) manager.order[i] = order[i];
    unit->enabled = 0;
    manager.count++;
    return km_start(count, 0);
}

int km_link(const char *path)
{
    int i = manager.count;
    if (i >= KM_MAX || path[0] != '/' || tr_strcpy_checked(manager.path[i], KM_PATH, path))
        return km_error("unit table full or invalid path");
    manager.count++;
    if (km_load(0) || km_save()) {
        manager.count--;
        manager.path[i][0] = 0;
        tr_memset((char *)&km_units[i], 0, sizeof(km_units[i]));
        tr_memset((char *)&manager.state[i], 0, sizeof(manager.state[i]));
        km_load(0);
        return 2;
    }
    return 0;
}

int km_edge(int parent, int dependency, int required)
{
    struct ki_config_error error;
    int i, n, order[KM_MAX];
    struct ki_service *unit;
    int *count;
    if (parent < 0 || dependency < 0) return km_error("unknown dependency");
    unit = &km_units[parent];
    count = required ? &unit->requires_count : &unit->wants_count;
    for (i = 0; i < *count; i++) {
        const char *existing = required ? unit->requires[i] : unit->wants[i];
        if (same(existing, km_units[dependency].name)) return 0;
    }
    if (*count >= KI_MAX_DEPS) return km_error("too many dependencies");
    if (required) tr_strcpy_checked(unit->requires[*count], KI_NAME_CAP, km_units[dependency].name);
    else tr_strcpy_checked(unit->wants[*count], KI_NAME_CAP, km_units[dependency].name);
    (*count)++;
    for (i = 0; i < manager.count; i++) {
        km_staging[i] = km_units[i];
        km_staging[i].enabled = 1;
    }
    if (ki_order(km_staging, manager.count, 0, order, &n, &error)) {
        (*count)--;
        return km_error(error.message);
    }
    for (i = 0; i < n; i++) manager.order[i] = order[i];
    return 0;
}
