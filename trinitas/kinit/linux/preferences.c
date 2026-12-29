/* SPDX-License-Identifier: EUPL-1.2 */
/* KIP v1 uses native T27 cells, never a dump of the live supervisor.
 * One rename publishes the complete configuration. No PID, descriptor,
 * pointer, environment variable or pending action survives power-off. */
#include "manager.h"

#define SETTINGS "/data/.kinit"
#define NEXT SETTINGS ".new"
#define NOENT (-2)
#define TRUNC 00001000
#define cells km_buffer.words
#ifdef __K3_NATIVE_T27__
_Static_assert(sizeof(km_buffer.words) == sizeof(km_file), "T27 cell views");
#endif

static int data_path(const char *s)
{
    int i;
    if (tr_strncmp(s, "/data/", 6) || !s[6]) return 0;
    for (i = 6; s[i]; i++) {
        if (s[i-1] != '/') continue;
        if (s[i] == '/' || (s[i] == '.' && (s[i+1] == '/' || !s[i+1] ||
            (s[i+1] == '.' && (!s[i+2] || s[i+2] == '/'))))) return 0;
    }
    return s[i-1] != '/' && !same(s, SETTINGS) && !same(s, NEXT);
}

int km_boot_target(int i)
{
    if (i < 0 || i >= manager.count || km_units[i].type != KI_TARGET) return 0;
    const char *s = km_units[i].name;
    return same(s, "multi-user.target") || same(s, "graphical.target") ||
           same(s, "rescue.target") || same(s, "emergency.target");
}

static int append(int *pos, const char *text)
{
    long n = tr_strlen(text) + 1;
    if (*pos + n >= (long)sizeof(km_file)) return -1;
    tr_memcpy(km_file + *pos, text, n);
    *pos += n;
    return 0;
}

int km_save(void)
{
    int i, n = 8;
    long fd, wrote;
    if (!manager.persistent) return 0;
    if (manager.persistent < 0) return km_error("repair " SETTINGS " before saving");
    km_file[0] = 'K'; km_file[1] = 'I'; km_file[2] = 'P'; km_file[3] = 1;
    km_file[4] = manager.log_console;
    km_file[5] = km_journal.threshold;
    km_file[6] = manager.watchdogs;
    km_file[7] = 0;
    if (append(&n, km_units[manager.default_target].name)) goto full;
    for (i = 0; i < manager.count; i++) {
        struct km_custom *c = &manager.custom[i];
        if (i >= manager.installed && !data_path(manager.path[i])) continue;
        if (append(&n, manager.path[i]) || n + 6 >= (long)sizeof(km_file)) goto full;
        km_file[n++] = manager.state[i].enabled;
        km_file[n++] = manager.state[i].masked;
        cells[n++] = c->restart;
        cells[n++] = c->watchdog;
        cells[n++] = c->burst;
        cells[n++] = c->stop;
        if (append(&n, km_override[i])) goto full;
        km_file[7]++;
    }
    fd = tr_open(NEXT, TR_O_WRONLY + TR_O_CREAT + TR_O_NOFOLLOW + TRUNC, 0600);
    if (fd >= 0) {
        wrote = tr_write_all(&manager.io, fd, km_file, n);
        if (!tr_close_input(0, fd) && wrote == n && !tr_rename(NEXT, SETTINGS)) return 0;
        tr_unlink(NEXT);
    }
    return km_error("cannot commit " SETTINGS " (check disk space)");
full:
    return km_error("configuration exceeds native settings capacity");
}

static char *take(int *pos, int size, int capacity)
{
    if (*pos >= size) return 0;
    char *s = km_file + *pos;
    long n = tr_strnlen(s, size - *pos);
    if (n >= capacity || n == size - *pos) return 0;
    *pos += n + 1;
    return s;
}

/* Called once before any service can run. Stage overrides and links, then
 * use the same parser and dependency checks as daemon-reload. km_load()
 * reuses km_file, so consume and validate the entire record first. */
static int decode(int size)
{
    int enabled[KM_MAX], masked[KM_MAX], i, j, pos = 8, target;
    if (size < pos || km_file[0] != 'K' || km_file[1] != 'I' ||
        km_file[2] != 'P' || km_file[3] != 1) return -1;
    int console = km_file[4], level = km_file[5], watch = km_file[6], count = km_file[7];
    if ((console != 0 && console != 1) || (watch != 0 && watch != 1) ||
        level < KI_LOG_DEBUG || level > KI_LOG_ERROR || count < 0 || count > KM_MAX) return -1;
    char *name = take(&pos, size, KI_NAME_CAP);
    if (!name) return -1;
    target = km_lookup(name);
    if (!km_boot_target(target)) return -1;
    for (i = 0; i < KM_MAX; i++) enabled[i] = -1;
    for (j = 0; j < count; j++) {
        char *path = take(&pos, size, KM_PATH);
        if (!path || !*path || pos + 6 >= size) return -1;
        for (i = 0; i < manager.count; i++)
            if (same(path, manager.path[i])) break;
        if (i == manager.count) {
            if (i >= KM_MAX || !data_path(path)) return -1;
            tr_strcpy_checked(manager.path[i], KM_PATH, path);
            manager.count++;
        }
        if (enabled[i] >= 0) return -1;
        int on = km_file[pos++], mask = km_file[pos++];
        if ((on != 0 && on != 1) || (mask != 0 && mask != 1)) return -1;
        enabled[i] = on;
        masked[i] = mask;
        struct km_custom *c = &manager.custom[i];
        c->restart = cells[pos++];
        c->watchdog = cells[pos++];
        c->burst = cells[pos++];
        c->stop = cells[pos++];
        if (c->restart < 0 || c->restart > KI_T27_MAX / 1000 + 1 ||
            c->watchdog < 0 || c->watchdog > KI_T27_MAX / 1000 + 1 ||
            (c->watchdog > 1 && c->watchdog < 101) ||
            c->burst < 0 || c->burst > 1000000 || c->stop < 0 || c->stop > KI_T27_MAX / 1000)
            return -1;
        char *text = take(&pos, size, KM_OVERRIDE);
        if (!text || (i == manager.console && (*text || mask || c->restart ||
            c->watchdog || c->stop || c->burst || on != manager.state[i].enabled))) return -1;
        tr_strcpy_checked(km_override[i], KM_OVERRIDE, text);
    }
    if (pos != size || km_load(0)) return -1;
    for (i = 0; i < manager.count; i++) {
        if (enabled[i] < 0) continue;
        manager.state[i].enabled = enabled[i];
        manager.state[i].masked = masked[i];
    }
    manager.default_target = target;
    manager.log_console = console;
    manager.watchdogs = watch;
    km_journal.threshold = level;
    return 0;
}

void km_preferences(void)
{
    struct tr_stat info;
    long rc = tr_stat_at(TR_AT_FDCWD, "/data", 0, &info);
    manager.installed = manager.count;
    if (rc == NOENT) return;
    manager.persistent = 1;
    if (!rc) {
        rc = tr_stat_at(TR_AT_FDCWD, SETTINGS, 0, &info);
        if (rc == NOENT) return;
        if (!rc && !decode(km_read(SETTINGS))) return;
    }
    while (manager.count > manager.installed) manager.path[--manager.count][0] = 0;
    tr_memset((char *)manager.custom, 0, sizeof(manager.custom));
    tr_memset((char *)km_override, 0, sizeof(km_override));
    manager.persistent = -1;
    km_console("kinit: invalid or unreadable " SETTINGS ", using installed units without saving\n");
    km_output.length = 0;
}
