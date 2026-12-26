/* SPDX-License-Identifier: EUPL-1.2 */
#include "boot.h"
static struct ki_boot boot;
int main(void)
{
    int action;
    int steps = 0;
    if (ki_boot_init(&boot) != KI_BOOT_GETPID) return -1;
    if (ki_boot_ack(&boot, KI_BOOT_GETPID, 1, 0) != KI_BOOT_OPEN_CONSOLE) return -2;
    if (ki_boot_ack(&boot, KI_BOOT_OPEN_CONSOLE, KI_BOOT_WORD_MAX, 0) != KI_BOOT_DUP_STDIO) return -3;
    while ((action = ki_boot_next(&boot)) != KI_BOOT_WAIT_CHILD) {
        if (++steps > 27) return -4;
        if (ki_boot_ack(&boot, action, 0, 0) < 0) return -5;
    }
    if (boot.state != KI_BOOT_RUNNING || !boot.services_started) return -6;
    if (ki_boot_ack(&boot, KI_BOOT_WAIT_CHILD, KI_BOOT_WORD_MAX, -17) != KI_BOOT_WAIT_CHILD) return -7;
    if (boot.last_reaped != KI_BOOT_WORD_MAX || boot.last_child_status != -17) return -8;
    if (ki_boot_request_shutdown(&boot, KI_BOOT_POWEROFF) != KI_BOOT_SERVICES_STOP) return -9;
    if (ki_boot_ack(&boot, KI_BOOT_SERVICES_STOP, 0, 0) != KI_BOOT_SYNC) return -10;
    if (ki_boot_ack(&boot, KI_BOOT_SYNC, 0, 0) != KI_BOOT_POWEROFF) return -11;
    if (ki_boot_ack(&boot, KI_BOOT_POWEROFF, 0, 0) != KI_BOOT_NONE) return -12;
    if (boot.state != KI_BOOT_DEGRADED || boot.last_error != KI_BOOT_RETURNED) return -13;
    if (ki_boot_retry(&boot) != KI_BOOT_POWEROFF) return -14;
    if (ki_boot_init_console(&boot) != KI_BOOT_GETPID) return -15;
    if (ki_boot_ack(&boot, KI_BOOT_GETPID, 2, 0) != KI_BOOT_NONE ||
        boot.state != KI_BOOT_REFUSED) return -16;
    if (ki_boot_init_console(&boot) != KI_BOOT_GETPID) return -17;
    if (ki_boot_ack(&boot, KI_BOOT_GETPID, 1, 0) != KI_BOOT_ENVIRONMENT) return -18;
    if (ki_boot_ack(&boot, KI_BOOT_ENVIRONMENT, 0, 0) != KI_BOOT_CONSOLE_SHELL) return -19;
    if (ki_boot_ack(&boot, KI_BOOT_CONSOLE_SHELL, -5, 0) != KI_BOOT_NONE ||
        boot.state != KI_BOOT_DEGRADED || boot.last_error != -5) return -20;
    if (ki_boot_retry(&boot) != KI_BOOT_CONSOLE_SHELL) return -21;
    if (ki_boot_ack(&boot, KI_BOOT_CONSOLE_SHELL, 0, 0) != KI_BOOT_NONE ||
        boot.state != KI_BOOT_RUNNING || boot.services_started) return -22;
    return 42;
}
