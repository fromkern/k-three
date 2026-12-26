/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef KINIT_BOOT_H
#define KINIT_BOOT_H
#define KI_BOOT_WORD_MAX 3812798742493L
#define KI_BOOT_NEW 0
#define KI_BOOT_STARTING 1
#define KI_BOOT_RUNNING 2
#define KI_BOOT_DEGRADED 3
#define KI_BOOT_REFUSED 4
#define KI_BOOT_SHUTTING_DOWN 5
#define KI_BOOT_NONE 0
#define KI_BOOT_GETPID 1
#define KI_BOOT_OPEN_CONSOLE 2
#define KI_BOOT_DUP_STDIO 3
#define KI_BOOT_CLOSE_CONSOLE 4
#define KI_BOOT_CHDIR_ROOT 5
#define KI_BOOT_ENVIRONMENT 6
#define KI_BOOT_MKDIR 7
#define KI_BOOT_VERIFY_DIRECTORY 8
#define KI_BOOT_MOUNT 9
#define KI_BOOT_VERIFY_MOUNT 10
#define KI_BOOT_SERVICES_START 11
#define KI_BOOT_WAIT_CHILD 12
#define KI_BOOT_SERVICES_STOP 13
#define KI_BOOT_SYNC 14
#define KI_BOOT_REBOOT 15
#define KI_BOOT_POWEROFF 16
#define KI_BOOT_CONSOLE_SHELL 17
#define KI_BOOT_INVALID -1
#define KI_BOOT_NOT_PID1 -2
#define KI_BOOT_RETURNED -3
/* Adapter result1 means the resource already exists/busy, NOT success. The
 * corresponding VERIFY action must confirm directory type or mounted fs type. */
#define KI_BOOT_EXISTING 1
struct ki_boot {
    int state;
    int action;
    int failed_action;
    int argument;
    int filesystem;
    int console_only;
    int pid_verified;
    int services_started;
    int shutdown;
    long console_fd;
    long last_error;
    long last_reaped;
    long last_child_status;
};
int ki_boot_init(struct ki_boot *boot);
/* Minimal ramfs profile. Linux has already installed fds 0..2 and root cwd.
 * Require a real PID 1, environment setup and shell startup on that console. */
int ki_boot_init_console(struct ki_boot *boot);
/* Pending action remains stable until a matching acknowledgement. */
int ki_boot_next(const struct ki_boot *boot);
/* detail is native child exit/status data only for WAIT_CHILD; no binary Linux
 * wait-status encoding is imposed. result is positive reaped PID, zero idle,
 * or a negative error for WAIT_CHILD. Other actions require zero success,
 * except GETPID (must1), OPEN_CONSOLE (fd>=0), MKDIR/MOUNT (zero or EXISTING). */
int ki_boot_ack(struct ki_boot *boot, int action, long result, long detail);
int ki_boot_retry(struct ki_boot *boot);
/* Allowed from RUNNING or recoverable DEGRADED after PID1 was verified.
 * mode must KI_BOOT_REBOOT or KI_BOOT_POWEROFF. */
int ki_boot_request_shutdown(struct ki_boot *boot, int mode);
const char *ki_boot_path(const struct ki_boot *boot);
const char *ki_boot_filesystem(const struct ki_boot *boot);
#endif
