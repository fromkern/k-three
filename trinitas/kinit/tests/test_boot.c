/* SPDX-License-Identifier: EUPL-1.2 */
#include "boot.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static struct ki_boot boot;
static void acknowledge(int action, long result)
{
    assert(ki_boot_next(&boot) == action);
    assert(ki_boot_ack(&boot, action, result, 0) >= 0);
}
static void to_mounts(long fd)
{
    assert(ki_boot_init(&boot) == KI_BOOT_GETPID);
    acknowledge(KI_BOOT_GETPID, 1);
    assert(!strcmp(ki_boot_path(&boot), "/dev/console"));
    acknowledge(KI_BOOT_OPEN_CONSOLE, fd);
    assert(boot.console_fd == fd);
    for (int target = 0; target < 3; target++) {
        assert(boot.argument == target);
        acknowledge(KI_BOOT_DUP_STDIO, 0);
    }
    if (fd > 2) acknowledge(KI_BOOT_CLOSE_CONSOLE, 0);
    assert(!strcmp(ki_boot_path(&boot), "/"));
    acknowledge(KI_BOOT_CHDIR_ROOT, 0);
    acknowledge(KI_BOOT_ENVIRONMENT, 0);
}
static void mount_filesystems(void)
{
    const char *paths[] = {"/proc", "/sys", "/dev", "/run"};
    const char *types[] = {"proc", "sysfs", "devtmpfs", "tmpfs"};
    for (int i = 0; i < 4; i++) {
        assert(boot.filesystem == i && !strcmp(ki_boot_path(&boot), paths[i]));
        acknowledge(KI_BOOT_MKDIR, 0);
        assert(!strcmp(ki_boot_filesystem(&boot), types[i]));
        acknowledge(KI_BOOT_MOUNT, 0);
    }
}
static void finish_mounts(void)
{
    mount_filesystems();
    acknowledge(KI_BOOT_SERVICES_START, 0);
    assert(boot.state == KI_BOOT_RUNNING && boot.services_started);
}
int main(void)
{
    /* A partially started transaction must be stopped even when start failed. */
    to_mounts(3);
    mount_filesystems();
    acknowledge(KI_BOOT_SERVICES_START, -12);
    assert(boot.state == KI_BOOT_DEGRADED);
    assert(ki_boot_request_shutdown(&boot, KI_BOOT_POWEROFF) == KI_BOOT_SERVICES_STOP);

    assert(ki_boot_init(0) == KI_BOOT_INVALID);
    assert(ki_boot_init(&boot) == KI_BOOT_GETPID);
    assert(ki_boot_next(&boot) == KI_BOOT_GETPID); /* acknowledgement required */
    assert(ki_boot_ack(&boot, KI_BOOT_OPEN_CONSOLE, 3, 0) == KI_BOOT_INVALID);
    acknowledge(KI_BOOT_GETPID, 7);
    assert(boot.state == KI_BOOT_REFUSED && !boot.pid_verified);
    assert(ki_boot_retry(&boot) == KI_BOOT_INVALID);
    assert(ki_boot_request_shutdown(&boot, KI_BOOT_REBOOT) == KI_BOOT_INVALID);
    assert(ki_boot_init(&boot) == KI_BOOT_GETPID);
    acknowledge(KI_BOOT_GETPID, 1);
    acknowledge(KI_BOOT_OPEN_CONSOLE, -5);
    assert(boot.state == KI_BOOT_DEGRADED && boot.last_error == -5);
    assert(ki_boot_next(&boot) == KI_BOOT_NONE);
    assert(ki_boot_retry(&boot) == KI_BOOT_OPEN_CONSOLE);
    acknowledge(KI_BOOT_OPEN_CONSOLE, 3);
    assert(boot.pid_verified && boot.state == KI_BOOT_STARTING);
    to_mounts(0); /* Never close retained stdin/stdout/stderr. */
    finish_mounts();
    acknowledge(KI_BOOT_WAIT_CHILD, 0);
    assert(boot.last_reaped == 0);
    assert(ki_boot_ack(&boot, KI_BOOT_WAIT_CHILD, KI_BOOT_WORD_MAX, -12) == KI_BOOT_WAIT_CHILD);
    assert(boot.last_reaped == KI_BOOT_WORD_MAX && boot.last_child_status == -12);
    assert(ki_boot_ack(&boot, KI_BOOT_WAIT_CHILD, 1, 0) == KI_BOOT_INVALID);
    acknowledge(KI_BOOT_WAIT_CHILD, -4);
    assert(boot.state == KI_BOOT_DEGRADED);
    assert(ki_boot_retry(&boot) == KI_BOOT_WAIT_CHILD && boot.state == KI_BOOT_RUNNING);
    assert(ki_boot_request_shutdown(&boot, KI_BOOT_REBOOT) == KI_BOOT_SERVICES_STOP);
    acknowledge(KI_BOOT_SERVICES_STOP, -8);
    assert(boot.state == KI_BOOT_DEGRADED && boot.last_error == -8);
    assert(ki_boot_retry(&boot) == KI_BOOT_SERVICES_STOP);
    acknowledge(KI_BOOT_SERVICES_STOP, 0);
    acknowledge(KI_BOOT_SYNC, 0);
    acknowledge(KI_BOOT_REBOOT, 0); /* A returning reboot never means success. */
    assert(boot.state == KI_BOOT_DEGRADED && boot.last_error == KI_BOOT_RETURNED);
    assert(ki_boot_retry(&boot) == KI_BOOT_REBOOT);
    acknowledge(KI_BOOT_REBOOT, -20);
    assert(boot.last_error == -20 && boot.state == KI_BOOT_DEGRADED);
    to_mounts(9);
    acknowledge(KI_BOOT_MKDIR, KI_BOOT_EXISTING);
    assert(ki_boot_next(&boot) == KI_BOOT_VERIFY_DIRECTORY);
    acknowledge(KI_BOOT_VERIFY_DIRECTORY, 0);
    acknowledge(KI_BOOT_MOUNT, KI_BOOT_EXISTING);
    assert(boot.filesystem == 0 && ki_boot_next(&boot) == KI_BOOT_VERIFY_MOUNT);
    acknowledge(KI_BOOT_VERIFY_MOUNT, -17);
    assert(boot.filesystem == 0 && boot.state == KI_BOOT_DEGRADED);
    assert(ki_boot_retry(&boot) == KI_BOOT_VERIFY_MOUNT);
    acknowledge(KI_BOOT_VERIFY_MOUNT, 0);
    assert(boot.filesystem == 1 && ki_boot_next(&boot) == KI_BOOT_MKDIR);
    assert(ki_boot_ack(&boot, KI_BOOT_MKDIR, 2, 0) == KI_BOOT_INVALID);
    acknowledge(KI_BOOT_MKDIR, -7);
    assert(ki_boot_request_shutdown(&boot, KI_BOOT_POWEROFF) == KI_BOOT_SYNC);
    acknowledge(KI_BOOT_SYNC, 0);
    acknowledge(KI_BOOT_POWEROFF, 0);
    assert(boot.state == KI_BOOT_DEGRADED);
    assert(ki_boot_request_shutdown(&boot, KI_BOOT_POWEROFF) == KI_BOOT_INVALID);
    puts("host boot: PID1 refusal, console stdio, verified mounts, reap events, error recovery and returning shutdown passed");
    return 0;
}
