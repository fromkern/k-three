/* SPDX-License-Identifier: GPL-2.0 WITH Linux-syscall-note */
#ifndef _UAPI_ASM_K3_SIGCONTEXT_H
#define _UAPI_ASM_K3_SIGCONTEXT_H

#include <linux/types.h>

#ifndef __ASSEMBLER__
struct sigcontext {
	__s64 regs[8];
	__u16 epc;
	__u16 status;
	__u8 mode;
	__u64 oldmask;
};
#endif

#endif /* _UAPI_ASM_K3_SIGCONTEXT_H */
