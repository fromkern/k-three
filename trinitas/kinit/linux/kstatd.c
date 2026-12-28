/* SPDX-License-Identifier: EUPL-1.2 */
#include "ku_system.h"
#include "kcontrol.h"

/* Publish one coherent snapshot per guest second. Readers opening the
 * destination see either the old inode or a completed replacement. */
int kstatd(const struct tr_io *io, char **envp)
{
    struct interval { long low, high, ns; } delay;
    struct tr_sysinfo info;
    struct ku_report out;
    const char *tmp = "/run/kstat.new";
    int notify = 0;
    for (int i = 0; envp[i]; i++)
        if (!tr_strcmp(envp[i], KC_NOTIFY_ENV)) notify = 1;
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
            long ready = 1;
            if (tr_write_all(io, KC_NOTIFY, (const char *)&ready, 1) != 1 ||
                tr_close_input(0, KC_NOTIFY)) return 1;
            notify = 0;
        }
        do { r = tr_syscall(__NR_nanosleep, (long)&delay, 0, 0); } while (r == -4);
        if (r < 0) return 1;
    }
}
