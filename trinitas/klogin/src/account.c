/* SPDX-License-Identifier: EUPL-1.2 */
#include "klogin.h"
static int copy_field(char *out, int capacity, const char *line, int start, int end)
{
    int i;
    if (end - start < 1 || end - start >= capacity) return -1;
    for (i = start; i < end; i++) out[i - start] = line[i];
    out[end - start] = 0;
    return 0;
}
int tr_login_name_valid(const char *name)
{
    int i;
    if (!name || !((name[0] >= 'a' && name[0] <= 'z') || name[0] == '_')) return 0;
    for (i = 0; i < TR_LOGIN_NAME; i++) {
        char c = name[i];
        if (!c) return 1;
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
              c == '_' || c == '-')) return 0;
    }
    return 0;
}
static int id_field(const char *line, int start, int end, long *value)
{
    int i;
    long n = 0;
    if (end == start) return -1;
    for (i = start; i < end; i++) {
        int digit = line[i] - '0';
        if (digit < 0 || digit > 9 || n > (3812798742493L - digit) / 10) return -1;
        n = n * 10 + digit;
    }
    *value = n;
    return 0;
}
int tr_account_parse(const char *line, long length, struct tr_account *out)
{
    int starts[7];
    int ends[7];
    int field = 0, i, n;
    if (!line || !out || length < 1 || length >= TR_LOGIN_LINE) return -1;
    n = (int)length;
    if (line[n - 1] == '\n') n--;
    starts[0] = 0;
    for (i = 0; i < n; i++) {
        if (line[i] < ' ' || line[i] > '~') return -1;
        if (line[i] == ':') {
            if (field >= 6) return -1;
            ends[field] = i;
            starts[++field] = i + 1;
        }
    }
    if (field != 6) return -1;
    ends[6] = n;
    if (copy_field(out->name, TR_LOGIN_NAME, line, starts[0], ends[0]) ||
        !tr_login_name_valid(out->name) ||
        id_field(line, starts[2], ends[2], &out->uid) ||
        id_field(line, starts[3], ends[3], &out->gid) ||
        copy_field(out->home, TR_LOGIN_PATH, line, starts[5], ends[5]) ||
        copy_field(out->shell, TR_LOGIN_PATH, line, starts[6], ends[6]) ||
        out->home[0] != '/' || out->shell[0] != '/') return -1;
    return 0;
}
int tr_login_authentication_available(void)
{
    /* Capability report, not a successful authentication operation. */
    return 0;
}
