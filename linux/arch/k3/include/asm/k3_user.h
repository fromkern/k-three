/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_USER_H
#define K3_USER_H

#include <asm/ptrace.h>

/* The trusted trap SP points at sp. On user entry the vector pushes the
 * exception prefix below it, then spills the hardware SP and PC above it.
 * This frame belongs to the task even while a syscall sleeps. */
struct k3_user_frame {
    struct k3_exception_frame exception;
    unsigned long sp;
    unsigned long pc;
};

void k3_start_thread(unsigned long entry, unsigned long sp, int argc,
                     unsigned long argv, unsigned long envp);
void __noreturn k3_enter_user(void);
long k3_dispatch_linux_syscall(const struct pt_regs *regs);

#endif
