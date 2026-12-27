/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef _UAPI_ASM_K3_PROCESS_H
#define _UAPI_ASM_K3_PROCESS_H

#define __NR_dup 41
#define __NR_ioctl 54
#define K3_TIOCGPGRP 0x540f
#define K3_TIOCSPGRP 0x5410

/* TRAP #0 uses r1 and r2 for the first two arguments. For calls with
 * more than three arguments r4 addresses the remaining T27 cells. */
#ifndef __ASSEMBLY__
struct k3_clone_tail {
    int *parent_tid;
    int *child_tid;
    unsigned long tls;
};
struct k3_prctl_tail {
    unsigned long arg3, arg4, arg5;
};
struct k3_clock_sleep_tail {
    const void *request;
    void *remaining;
};
struct k3_reboot_tail {
    unsigned int command;
    void *argument;
};
#endif
#endif
