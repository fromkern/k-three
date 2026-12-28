/* SPDX-License-Identifier: EUPL-1.2 */
#include "manager.h"

/* Narrow systemd-style service syntax. Translate into the existing strict
 * Trinitas parser, including its Exec quoting, bounds and duplicate checks. */
static int append(char *dst, int *at, const char *value)
{
    int n = tr_strlen(value);
    if (n >= KM_UNIT_TEXT - *at) return -1;
    tr_memcpy(dst + *at, value, n);
    *at += n;
    dst[*at] = 0;
    return 0;
}

static int syntax(struct ki_config_error *err, int line, const char *message)
{
    err->line = line;
    err->code = KI_E_SYNTAX;
    tr_strcpy_checked(err->message, sizeof(err->message), message);
    return -1;
}

static int dependencies(char *dest, int *n, char *value)
{
    while (*value) {
        char *start;
        int size;
        while (*value == ' ' || *value == '\t') value++;
        if (!*value) break;
        start = value;
        while (*value && *value != ' ' && *value != '\t') value++;
        size = value - start;
        if (*value) *value++ = 0;
        if (size > 8 && same(start + size - 8, ".service")) start[size - 8] = 0;
        if (append(dest, n, start) || append(dest, n, " ")) return -1;
    }
    return 0;
}

int km_hook(const char *exec, struct ki_service *hook, struct ki_config_error *err)
{
    char text[KM_UNIT_TEXT];
    int at = 0;
    if (append(text, &at, "[Service]\nName=reload\nExec=") || append(text, &at, exec))
        return syntax(err, 0, "reload command too long");
    return ki_parse_service(text, at, hook, err);
}

int km_parse(const char *path, char *text, int size, struct ki_service *unit,
             char *description, char *reload, long *watchdog, struct ki_config_error *err)
{
    char normalized[KM_UNIT_TEXT], name[KI_NAME_CAP];
    int notify = 0, pos = 0, section = 0, n = 0, line = 0, installed = 0, length;
    const char *base = path;
    description[0] = reload[0] = 0;
    *watchdog = 0;
    for (int i = 0; i < size; i++)
        if (!text[i]) return syntax(err, 0, "embedded NUL");
    while (pos < size) {
        char *key = text + pos, *value;
        int end;
        line++;
        while (pos < size && text[pos] != '\n') pos++;
        end = pos;
        if (pos < size) pos++;
        while (end > key - text && (text[end - 1] == '\r' || text[end - 1] == ' ' ||
                                     text[end - 1] == '\t')) end--;
        while (*key == ' ' || *key == '\t') key++;
        if (key >= text + end || *key == '#' || *key == ';') continue;
        if (!section) {
            if (text + end - key != 6 || tr_strncmp(key, "[Unit]", 6))
                return ki_parse_service(text, size, unit, err);
            for (int j = 0; path[j]; j++) if (path[j] == '/') base = path + j + 1;
            length = tr_strlen(base) - 8;
            if (length < 1 || length >= KI_NAME_CAP || !same(base + length, ".service"))
                return syntax(err, line, "expected NAME.service");
            tr_memcpy(name, base, length);
            name[length] = 0;
            if (append(normalized, &n, "[Service]\nName=") || append(normalized, &n, name) ||
                append(normalized, &n, "\n")) goto large;
            section = 1;
            continue;
        }
        text[end] = 0;
        if (section == 1 && same(key, "[Service]")) { section = 2; continue; }
        if (section == 2 && same(key, "[Install]")) { section = 3; continue; }
        value = key;
        while (*value && *value != '=') value++;
        if (!*value) return syntax(err, line, "expected key=value");
        *value++ = 0;
        if (section == 1 && same(key, "Description")) {
            if (description[0] || !*value || tr_strcpy_checked(description, KM_DESCRIPTION, value))
                return syntax(err, line, "invalid or duplicate description");
        } else if (section == 1 && (same(key, "After") || same(key, "Requires") || same(key, "Wants"))) {
            if (append(normalized, &n, key) || append(normalized, &n, "=") ||
                dependencies(normalized, &n, value) || append(normalized, &n, "\n")) goto large;
        } else if (section == 2 && same(key, "Type") && same(value, "notify")) {
            /* Keep duplicate Type detection in the shared simple/oneshot
             * parser. Only the Linux profile owns a readiness transport. */
            if (append(normalized, &n, "Type=simple\n")) goto large;
            notify = 1;
        } else if (section == 2 && same(key, "WatchdogSec")) {
            long seconds = 0;
            if (*watchdog) return syntax(err, line, "duplicate WatchdogSec");
            while (*value) {
                int digit = *value++ - '0';
                if (digit < 0 || digit > 9 || seconds > (KI_T27_MAX / 1000 - digit) / 10)
                    return syntax(err, line, "invalid WatchdogSec");
                seconds = seconds * 10 + digit;
            }
            if (!seconds) return syntax(err, line, "expected positive watchdog seconds");
            *watchdog = seconds * 1000;
        } else if (section == 2 && same(key, "ExecReload")) {
            if (reload[0] || !*value || tr_strcpy_checked(reload, KC_TEXT, value) ||
                km_hook(reload, unit, err))
                return syntax(err, line, "invalid or duplicate ExecReload");
        } else if (section == 2 && (same(key, "ExecStart") || same(key, "Type") || same(key, "Restart"))) {
            if (append(normalized, &n, same(key, "ExecStart") ? "Exec" : key) ||
                append(normalized, &n, "=") || append(normalized, &n, value) ||
                append(normalized, &n, "\n")) goto large;
        } else if (section == 3 && same(key, "WantedBy") && !installed && same(value, "multi-user.target")) {
            installed = 1;
        } else return syntax(err, line, "unsupported or misplaced unit directive");
    }
    if (!section) return ki_parse_service(text, size, unit, err);
    if (!installed) return syntax(err, line, "expected WantedBy=multi-user.target");
    if (ki_parse_service(normalized, n, unit, err)) return -1;
    if (reload[0] && unit->type != KI_SIMPLE)
        return syntax(err, line, "ExecReload requires a simple or notify service");
    if (unit->type == KI_TARGET) return syntax(err, line, "invalid service type");
    if (*watchdog && !notify) return syntax(err, line, "WatchdogSec requires notify");
    if (notify) unit->type = KM_NOTIFY;
    return 0;
large:
    return syntax(err, line, "normalized service too large");
}

/* OnActiveSec is relative to activation, not wall time. Reject values that
 * cannot be converted exactly to the one-cell monotonic millisecond clock. */
static long interval(const char *value)
{
    long n = 0;
    while (*value >= '0' && *value <= '9') {
        long digit = *value++ - '0';
        if (n > (KI_T27_MAX - digit) / 10) return -1;
        n = n * 10 + digit;
    }
    if (same(value, "ms")) return n;
    if ((*value && !same(value, "s")) || n > KI_T27_MAX / 1000) return -1;
    return n * 1000;
}

/* A return value of zero delegates non-trigger files to km_parse. */
int km_parse_trigger(const char *path, char *text, int size, struct ki_service *unit,
                     struct km_trigger *spec, struct ki_config_error *err)
{
    const char *name = path;
    int at = 0, n, type, line = 0, section = 0;
    char identity[KI_NAME_CAP + 32];
    for (int k = 0; path[k]; k++) if (path[k] == '/') name = path + k + 1;
    n = tr_strlen(name);
    if (n >= 6 && same(name + n - 6, ".timer")) type = KM_TIMER;
    else if (n >= 5 && same(name + n - 5, ".path")) type = KM_PATH_UNIT;
    else return 0;
    if (n >= KI_NAME_CAP) return syntax(err, 0, "trigger name too long");
    for (int k = 0; k < n; k++)
        if (name[k] <= ' ' || name[k] > '~') return syntax(err, 0, "invalid trigger name");
    /* Reuse the common name and lifecycle defaults for a non-process unit. */
    tr_strcpy_checked(identity, sizeof(identity), "[Target]\nName=");
    int prefix = tr_strlen(identity);
    tr_strcpy_checked(identity + prefix, sizeof(identity) - prefix, name);
    if (ki_parse_service(identity, tr_strlen(identity), unit, err)) return -1;
    unit->type = type;
    spec->path[0] = spec->service[0] = 0;
    spec->delay = 0;
    while (at < size) {
        char *key = text + at, *value;
        line++;
        while (at < size && text[at] != '\n') {
            if (!text[at]) return syntax(err, line, "embedded NUL");
            at++;
        }
        text[at++] = 0;
        if (!*key || *key == '#' || *key == ';') continue;
        if (!section) {
            if (!same(key, type == KM_TIMER ? "[Timer]" : "[Path]"))
                return syntax(err, line, "expected trigger section");
            section = 1;
            continue;
        }
        value = key;
        while (*value && *value != '=') value++;
        if (!*value) return syntax(err, line, "expected key=value");
        *value++ = 0;
        if (same(key, "Unit")) {
            int length = tr_strlen(value);
            if (length <= 8 || !same(value + length - 8, ".service") || spec->service[0])
                return syntax(err, line, "expected one Unit=NAME.service");
            value[length - 8] = 0;
            if (tr_strcpy_checked(spec->service, KI_NAME_CAP, value))
                return syntax(err, line, "service name too long");
        } else if (type == KM_TIMER && same(key, "OnActiveSec") && !spec->delay) {
            spec->delay = interval(value);
            if (spec->delay <= 0) return syntax(err, line, "expected positive timer interval");
        } else if (type == KM_PATH_UNIT && same(key, "PathExists") && !spec->path[0]) {
            if (*value != '/' || tr_strcpy_checked(spec->path, KM_PATH, value))
                return syntax(err, line, "expected absolute path");
        } else return syntax(err, line, "unsupported or duplicate trigger directive");
    }
    if (!spec->delay && !spec->path[0]) return syntax(err, line, "missing trigger condition");
    if (!spec->service[0]) {
        n -= type == KM_TIMER ? 6 : 5;
        tr_memcpy(spec->service, name, n);
        spec->service[n] = 0;
    }
    return 1;
}
