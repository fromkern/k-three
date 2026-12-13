/* SPDX-License-Identifier: EUPL-1.2 */
#include "config.h"
static int equal(const char *a, const char *b)
{
    int i = 0;
    while (a[i] && a[i] == b[i]) i++;
    return a[i] == b[i];
}
static void copy(char *dst, const char *src)
{
    int i = 0;
    while (src[i]) { dst[i] = src[i]; i++; }
    dst[i] = 0;
}
static int fail(struct ki_config_error *error, int line, int code, const char *msg)
{
    if (error) { error->line = line; error->code = code; copy(error->message, msg); }
    return -1;
}
static int space(char c) { return c == ' ' || c == '\t' || c == '\r'; }
static int name_ok(const char *s)
{
    int i = 0;
    if (!s[0] || s[0] == '.' || s[0] == '-') return 0;
    while (s[i]) {
        char c = s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.')) return 0;
        i++;
        if (i >= KI_NAME_CAP) return 0;
    }
    return 1;
}
static int number(const char *s, long *value)
{
    long n = 0;
    int i = 0;
    if (!s[0]) return -1;
    while (s[i]) {
        int digit = s[i] - '0';
        if (digit < 0 || digit > 9 || n > (KI_T27_MAX - digit) / 10) return -1;
        n = n * 10 + digit;
        i++;
    }
    *value = n;
    return 0;
}
static int deps(const char *value, char names[KI_MAX_DEPS][KI_NAME_CAP], int *count)
{
    int pos = 0;
    *count = 0;
    while (value[pos]) {
        int n = 0;
        int j;
        while (space(value[pos])) pos++;
        if (!value[pos]) break;
        if (*count >= KI_MAX_DEPS) return -1;
        while (value[pos] && !space(value[pos])) {
            if (n >= KI_NAME_CAP - 1) return -1;
            names[*count][n++] = value[pos++];
        }
        names[*count][n] = 0;
        if (!name_ok(names[*count])) return -1;
        for (j = 0; j < *count; j++) if (equal(names[j], names[*count])) return -1;
        (*count)++;
    }
    return *count ? 0 : -1;
}
/* Quoting groups arguments; backslash escapes the following printable character.
 * Shell metacharacters have no special meaning and are passed literally. */
static int arguments(const char *s, struct ki_service *out)
{
    int p = 0;
    out->argc = 0;
    while (s[p]) {
        int n = 0;
        char quote = 0;
        while (space(s[p])) p++;
        if (!s[p]) break;
        if (out->argc >= KI_MAX_ARGS) return -1;
        while (s[p] && (quote || !space(s[p]))) {
            char c = s[p++];
            if (c == '\\') {
                if (!s[p]) return -1;
                c = s[p++];
            } else if (c == '\'' || c == '"') {
                if (!quote) { quote = c; continue; }
                if (quote == c) { quote = 0; continue; }
            }
            if (n >= KI_ARG_CAP - 1 || c < ' ') return -1;
            out->args[out->argc][n++] = c;
        }
        if (quote) return -1;
        out->args[out->argc][n] = 0;
        out->argc++;
    }
    return out->argc && out->args[0][0] == '/' ? 0 : -1;
}
int ki_parse_service(const char *text, int length, struct ki_service *out,
                     struct ki_config_error *error)
{
    char line[KI_LINE_CAP];
    int seen[15];
    int section = 0;
    int position = 0;
    int lineno = 0;
    int i;
    if (error) { error->line = 0; error->code = 0; error->message[0] = 0; }
    if (!text || !out || length < 0 || length > KI_CONFIG_CAP)
        return fail(error, 0, KI_E_BOUND, "invalid configuration size or pointer");
    /* Initialize live fields, avoiding a full storage sweep on word characters. */
    out->name[0] = 0;
    out->exec[0] = 0;
    out->argc = 0;
    out->type = KI_SIMPLE;
    out->restart = KI_CONFIG_RESTART_NO;
    out->after_count = 0;
    out->requires_count = 0;
    out->wants_count = 0;
    for (i = 0; i < KI_MAX_ARGS; i++) out->args[i][0] = 0;
    for (i = 0; i < KI_MAX_DEPS; i++) {
        out->after[i][0] = 0;
        out->requires[i][0] = 0;
        out->wants[i][0] = 0;
    }
    for (i = 0; i < 15; i++) seen[i] = 0;
    out->enabled = -1;
    out->restart_delay = 1000;
    out->restart_limit = 5;
    out->restart_window = 10000;
    out->start_timeout = 30000;
    out->stop_timeout = 10000;
    while (position < length) {
        int n = 0;
        int start = 0;
        int end;
        int sep;
        int key = -1;
        char *value;
        lineno++;
        while (position < length && text[position] != '\n') {
            char c = text[position++];
            if (!c || (c < ' ' && c != '\t' && c != '\r'))
                return fail(error, lineno, KI_E_SYNTAX, "embedded NUL or control character");
            if (n >= KI_LINE_CAP - 1)
                return fail(error, lineno, KI_E_BOUND, "configuration line too long");
            line[n++] = c;
        }
        if (position < length) position++;
        while (start < n && space(line[start])) start++;
        while (n > start && space(line[n - 1])) n--;
        line[n] = 0;
        if (start == n || line[start] == '#' || line[start] == ';') continue;
        if (line[start] == '[') {
            if (section) return fail(error, lineno, KI_E_DUPLICATE, "duplicate section");
            if (equal(line + start, "[Service]")) section = 1;
            else if (equal(line + start, "[Target]")) { section = 2; out->type = KI_TARGET; }
            else return fail(error, lineno, KI_E_SYNTAX, "unknown section");
            continue;
        }
        if (!section) return fail(error, lineno, KI_E_SYNTAX, "directive before section");
        sep = start;
        while (sep < n && line[sep] != '=') sep++;
        if (sep == n) return fail(error, lineno, KI_E_SYNTAX, "expected key=value");
        end = sep;
        while (end > start && space(line[end - 1])) end--;
        line[end] = 0;
        value = line + sep + 1;
        while (space(*value)) value++;
        if (equal(line + start, "Name")) key = 0;
        else if (equal(line + start, "Exec")) key = 1;
        else if (equal(line + start, "Type")) key = 2;
        else if (equal(line + start, "Restart")) key = 3;
        else if (equal(line + start, "Enabled")) key = 4;
        else if (equal(line + start, "RestartDelay")) key = 5;
        else if (equal(line + start, "RestartLimit")) key = 6;
        else if (equal(line + start, "RestartWindow")) key = 7;
        else if (equal(line + start, "StartTimeout")) key = 8;
        else if (equal(line + start, "StopTimeout")) key = 9;
        else if (equal(line + start, "After")) key = 10;
        else if (equal(line + start, "Requires")) key = 11;
        else if (equal(line + start, "Wants")) key = 12;
        if (key < 0) return fail(error, lineno, KI_E_SYNTAX, "unknown directive");
        if (seen[key]) return fail(error, lineno, KI_E_DUPLICATE, "duplicate directive");
        seen[key] = 1;
        if (key == 0) {
            if (!name_ok(value)) return fail(error, lineno, KI_E_BOUND, "invalid or oversized unit name");
            copy(out->name, value);
        } else if (key == 1) {
            int size = 0;
            while (value[size]) size++;
            if (size >= KI_EXEC_CAP || arguments(value, out))
                return fail(error, lineno, KI_E_BOUND, "invalid Exec, quoting, path or argument limit");
            copy(out->exec, value);
        } else if (key == 2) {
            if (equal(value, "simple")) out->type = KI_SIMPLE;
            else if (equal(value, "oneshot")) out->type = KI_ONESHOT;
            else if (equal(value, "target")) out->type = KI_TARGET;
            else return fail(error, lineno, KI_E_SYNTAX, "invalid Type");
        } else if (key == 3) {
            if (equal(value, "no")) out->restart = KI_CONFIG_RESTART_NO;
            else if (equal(value, "on-failure")) out->restart = KI_CONFIG_RESTART_FAILURE;
            else if (equal(value, "always")) out->restart = KI_CONFIG_RESTART_ALWAYS;
            else return fail(error, lineno, KI_E_SYNTAX, "invalid Restart");
        } else if (key == 4) {
            if (equal(value, "true")) out->enabled = 1;
            else if (equal(value, "false")) out->enabled = 0;
            else return fail(error, lineno, KI_E_SYNTAX, "invalid Enabled");
        } else if (key >= 5 && key <= 9) {
            long number_value;
            if (number(value, &number_value))
                return fail(error, lineno, KI_E_BOUND, "expected nonnegative T27 decimal integer");
            if (key == 5) out->restart_delay = number_value;
            if (key == 6) out->restart_limit = number_value;
            if (key == 7) out->restart_window = number_value;
            if (key == 8) out->start_timeout = number_value;
            if (key == 9) out->stop_timeout = number_value;
        } else {
            int result = 0;
            if (key == 10) result = deps(value, out->after, &out->after_count);
            if (key == 11) result = deps(value, out->requires, &out->requires_count);
            if (key == 12) result = deps(value, out->wants, &out->wants_count);
            if (result) return fail(error, lineno, KI_E_BOUND, "invalid, duplicate or oversized dependency list");
        }
    }
    if (!seen[0] || (out->type != KI_TARGET && !seen[1]))
        return fail(error, lineno, KI_E_MISSING, "Name and executable required for service");
    if ((out->type == KI_TARGET && (seen[1] || seen[3])) ||
        (section == 2 && out->type != KI_TARGET))
        return fail(error, lineno, KI_E_SYNTAX, "target cannot have executable or restart policy");
    if (!out->restart_limit || out->restart_limit > 1000000 ||
        !out->restart_window || !out->stop_timeout)
        return fail(error, lineno, KI_E_BOUND, "invalid restart limit/window or stop timeout");
    return 0;
}
