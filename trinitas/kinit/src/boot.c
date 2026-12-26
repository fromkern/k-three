/* SPDX-License-Identifier: EUPL-1.2 */
#include "boot.h"
int ki_boot_init(struct ki_boot *b)
{
    if (!b) return KI_BOOT_INVALID;
    b->state = KI_BOOT_STARTING;
    b->action = KI_BOOT_GETPID;
    b->failed_action = KI_BOOT_NONE;
    b->argument = 0;
    b->filesystem = 0;
    b->console_only = 0;
    b->pid_verified = 0;
    b->services_started = 0;
    b->shutdown = 0;
    b->console_fd = -1;
    b->last_error = 0;
    b->last_reaped = 0;
    b->last_child_status = 0;
    return b->action;
}
int ki_boot_init_console(struct ki_boot *b)
{
    int action = ki_boot_init(b);
    if (action == KI_BOOT_GETPID) b->console_only = 1;
    return action;
}
int ki_boot_next(const struct ki_boot *b)
{
    if (!b) return KI_BOOT_INVALID;
    return b->action;
}
static int failed(struct ki_boot *b, long error)
{
    b->failed_action = b->action;
    b->action = KI_BOOT_NONE;
    b->last_error = error;
    b->state = KI_BOOT_DEGRADED;
    return KI_BOOT_NONE;
}
int ki_boot_ack(struct ki_boot *b, int action, long result, long detail)
{
    if (!b || action == KI_BOOT_NONE || action != b->action ||
        result < -KI_BOOT_WORD_MAX || result > KI_BOOT_WORD_MAX ||
        detail < -KI_BOOT_WORD_MAX || detail > KI_BOOT_WORD_MAX)
        return KI_BOOT_INVALID;
    if (action == KI_BOOT_REBOOT || action == KI_BOOT_POWEROFF)
        return failed(b, result < 0 ? result : KI_BOOT_RETURNED);
    if (result < 0) return failed(b, result);
    if (action == KI_BOOT_GETPID) {
        if (result != 1) {
            b->state = KI_BOOT_REFUSED;
            b->action = KI_BOOT_NONE;
            b->last_error = KI_BOOT_NOT_PID1;
            return KI_BOOT_NONE;
        }
        b->pid_verified = 1;
        b->action = b->console_only ? KI_BOOT_ENVIRONMENT : KI_BOOT_OPEN_CONSOLE;
    } else if (action == KI_BOOT_OPEN_CONSOLE) {
        b->console_fd = result;
        b->argument = 0;
        b->action = KI_BOOT_DUP_STDIO;
    } else if (action == KI_BOOT_WAIT_CHILD) {
        if (result == 1) return KI_BOOT_INVALID;
        if (result > 1) {
            b->last_reaped = result;
            b->last_child_status = detail;
        }
    } else if (action == KI_BOOT_MKDIR || action == KI_BOOT_MOUNT) {
        if (result != 0 && result != KI_BOOT_EXISTING) return KI_BOOT_INVALID;
        if (action == KI_BOOT_MKDIR) {
            b->action = result == KI_BOOT_EXISTING ? KI_BOOT_VERIFY_DIRECTORY : KI_BOOT_MOUNT;
        } else if (result == KI_BOOT_EXISTING) {
            b->action = KI_BOOT_VERIFY_MOUNT;
        } else {
            b->filesystem++;
            b->action = b->filesystem < 4 ? KI_BOOT_MKDIR : KI_BOOT_SERVICES_START;
        }
    } else {
        if (result != 0) return KI_BOOT_INVALID;
        if (action == KI_BOOT_DUP_STDIO) {
            b->argument++;
            if (b->argument == 3)
                b->action = b->console_fd > 2 ? KI_BOOT_CLOSE_CONSOLE : KI_BOOT_CHDIR_ROOT;
        } else if (action == KI_BOOT_CLOSE_CONSOLE) {
            b->console_fd = -1;
            b->action = KI_BOOT_CHDIR_ROOT;
        } else if (action == KI_BOOT_CHDIR_ROOT) {
            b->action = KI_BOOT_ENVIRONMENT;
        } else if (action == KI_BOOT_ENVIRONMENT) {
            b->action = b->console_only ? KI_BOOT_CONSOLE_SHELL : KI_BOOT_MKDIR;
        } else if (action == KI_BOOT_CONSOLE_SHELL) {
            b->state = KI_BOOT_RUNNING;
            b->action = KI_BOOT_NONE;
        } else if (action == KI_BOOT_VERIFY_DIRECTORY) {
            b->action = KI_BOOT_MOUNT;
        } else if (action == KI_BOOT_VERIFY_MOUNT) {
            b->filesystem++;
            b->action = b->filesystem < 4 ? KI_BOOT_MKDIR : KI_BOOT_SERVICES_START;
        } else if (action == KI_BOOT_SERVICES_START) {
            b->services_started = 1;
            b->state = KI_BOOT_RUNNING;
            b->action = KI_BOOT_WAIT_CHILD;
        } else if (action == KI_BOOT_SERVICES_STOP) {
            b->services_started = 0;
            b->action = KI_BOOT_SYNC;
        } else if (action == KI_BOOT_SYNC) {
            b->action = b->shutdown;
        } else return KI_BOOT_INVALID;
    }
    return b->action;
}
int ki_boot_retry(struct ki_boot *b)
{
    if (!b || b->state != KI_BOOT_DEGRADED || !b->failed_action)
        return KI_BOOT_INVALID;
    b->action = b->failed_action;
    b->failed_action = KI_BOOT_NONE;
    if (b->shutdown) b->state = KI_BOOT_SHUTTING_DOWN;
    else if (b->action == KI_BOOT_WAIT_CHILD) b->state = KI_BOOT_RUNNING;
    else b->state = KI_BOOT_STARTING;
    return b->action;
}
int ki_boot_request_shutdown(struct ki_boot *b, int mode)
{
    int needs_stop;
    if (!b || !b->pid_verified || b->shutdown ||
        (mode != KI_BOOT_REBOOT && mode != KI_BOOT_POWEROFF) ||
        (b->state != KI_BOOT_RUNNING && b->state != KI_BOOT_DEGRADED))
        return KI_BOOT_INVALID;
    /* A failed service transaction can already own children. */
    needs_stop = b->services_started || b->failed_action == KI_BOOT_SERVICES_START;
    b->shutdown = mode;
    b->state = KI_BOOT_SHUTTING_DOWN;
    b->failed_action = KI_BOOT_NONE;
    b->action = needs_stop ? KI_BOOT_SERVICES_STOP : KI_BOOT_SYNC;
    return b->action;
}
const char *ki_boot_path(const struct ki_boot *b)
{
    if (!b) return 0;
    if (b->action == KI_BOOT_OPEN_CONSOLE) return "/dev/console";
    if (b->action == KI_BOOT_CHDIR_ROOT) return "/";
    if (b->action != KI_BOOT_MKDIR && b->action != KI_BOOT_VERIFY_DIRECTORY &&
        b->action != KI_BOOT_MOUNT && b->action != KI_BOOT_VERIFY_MOUNT) return 0;
    if (b->filesystem == 0) return "/proc";
    if (b->filesystem == 1) return "/sys";
    if (b->filesystem == 2) return "/dev";
    if (b->filesystem == 3) return "/run";
    return 0;
}
const char *ki_boot_filesystem(const struct ki_boot *b)
{
    if (!b || (b->action != KI_BOOT_MOUNT && b->action != KI_BOOT_VERIFY_MOUNT)) return 0;
    if (b->filesystem == 0) return "proc";
    if (b->filesystem == 1) return "sysfs";
    if (b->filesystem == 2) return "devtmpfs";
    if (b->filesystem == 3) return "tmpfs";
    return 0;
}
