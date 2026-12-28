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
             char *description, char *reload, struct ki_config_error *err)
{
    char normalized[KM_UNIT_TEXT], name[KI_NAME_CAP];
    int notify = 0, pos = 0, section = 0, n = 0, line = 0, installed = 0, length;
    const char *base = path;
    description[0] = reload[0] = 0;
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
    if (notify) unit->type = KM_NOTIFY;
    return 0;
large:
    return syntax(err, line, "normalized service too large");
}
