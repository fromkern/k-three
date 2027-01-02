/* SPDX-License-Identifier: GPL-2.0-only WITH Linux-syscall-note */
#ifndef _UAPI_ASM_K3_SIGCONTEXT_H
#define _UAPI_ASM_K3_SIGCONTEXT_H

#include <linux/types.h>
#ifdef __K3_NATIVE_T27__
#include <asm-generic/signal.h>
#endif

#ifndef __ASSEMBLER__
#ifdef __K3_NATIVE_T27__
/* Native userspace signal frame storage. Delivery/return is not yet wired. */
struct sigcontext {
    int regs[8];
    unsigned long epc;
    unsigned long status;
    int mode;
    sigset_t oldmask;
};
#else
struct sigcontext {
	__s64 regs[8];
	__u16 epc;
	__u16 status;
	__u8 mode;
	__u64 oldmask;
};
#endif /* native / historical format */
#endif

#endif /* _UAPI_ASM_K3_SIGCONTEXT_H */
