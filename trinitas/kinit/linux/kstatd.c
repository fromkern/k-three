/* SPDX-License-Identifier: EUPL-1.2 */
#include "ku_system.h"
#include "kcontrol.h"

static int notify_cell(const struct tr_io *io, long value)
{
    return tr_write_all(io, KC_NOTIFY, (const char *)&value, 1) != 1;
}

/* Apply settings in the daemon before acknowledging them to kinit. */
static int configure(const struct tr_io *io, long *level, long *target)
{
    long cell;
    long n = tr_syscall(__NR_read, KC_CONFIG, (long)&cell, 1);
    if (n == -11 || n == -4) return 0;
    if (n != 1) return -1;
    if (cell == KC_GET_LEVEL) cell = *level;
    else if (cell == KC_GET_TARGET) cell = *target;
    else if (cell >= KC_LEVEL && cell <= KC_LEVEL + 7) *level = cell;
    else if (cell >= KC_JOURNAL && cell <= KC_AUTO) *target = cell;
    else return -1;
    return notify_cell(io, cell);
}

/* Publish one coherent snapshot per guest second. Readers opening the
 * destination see either the old inode or a completed replacement. */
int kstatd(const struct tr_io *io, char **envp)
{
    struct interval { long low, high, ns; } delay;
    struct tr_sysinfo info;
    struct ku_report out;
    const char *tmp = "/run/kstat.new";
    long level = KC_LEVEL + 6, target = KC_JOURNAL;
    int notify = 0, control = 0;
    for (int i = 0; envp[i]; i++)
        if (!tr_strcmp(envp[i], KC_NOTIFY_ENV)) notify = 1;
        else if (!tr_strcmp(envp[i], KC_CONFIG_ENV)) control = 1;
    if (control && !notify) return 1;
    delay.low = 1;
    delay.high = delay.ns = 0;
    for (;;) {
        long fd, r;
        int failed;
        if (ku_sysinfo(&info)) return 1;
        out.used = 0;
        ku_add(&out, "pid="); ku_number(&out, tr_getpid());
        ku_add(&out, "\nuptime="); ku_number(&out, info.uptime);
        ku_add(&out, "\nprocesses="); ku_number(&out, info.procs);
        ku_add(&out, "\nfree="); ku_number(&out, info.freeram);
        ku_add(&out, "\nunit="); ku_number(&out, info.mem_unit);
        ku_add(&out, "\n");
        fd = tr_open(tmp, TR_O_WRONLY + TR_O_CREAT + TR_O_NOFOLLOW + 00001000, 0644);
        if (fd < 0) return 1;
        failed = tr_write_all(io, fd, out.text, out.used) != out.used;
        if (tr_close_input(0, fd) || failed || tr_rename(tmp, "/run/kstat")) {
            tr_unlink(tmp);
            return 1;
        }
        if (notify) {
            if (notify_cell(io, control ? KC_STREAM : KC_READY)) return 1;
            if (!control && tr_close_input(0, KC_NOTIFY)) return 1;
            notify = 0;
        }
        if (control) {
            long began = tr_syscall(__NR_k3_uptime, 0, 0, 0);
            if (notify_cell(io, KC_HEARTBEAT)) return 1;
            if (level >= KC_LEVEL + 6 && target != KC_NULL) {
                if (target == KC_CONSOLE) {
                    const char *message = "kstatd: snapshot published\n";
                    if (tr_write_all(io, 2, message, tr_strlen(message)) < 0) return 1;
                } else if (notify_cell(io, KC_SNAPSHOT)) return 1;
            }
            delay.low = 0;
            delay.ns = 100000000;
            while (tr_syscall(__NR_k3_uptime, 0, 0, 0) - began < 1000) {
                if (configure(io, &level, &target)) return 1;
                r = tr_syscall(__NR_nanosleep, (long)&delay, 0, 0);
                if (r < 0 && r != -4) return 1;
            }
            continue;
        }
        do { r = tr_syscall(__NR_nanosleep, (long)&delay, 0, 0); } while (r == -4);
        if (r < 0) return 1;
    }
}
