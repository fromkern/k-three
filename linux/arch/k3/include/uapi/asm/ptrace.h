/* SPDX-License-Identifier: GPL-2.0-only WITH Linux-syscall-note */
#ifndef _UAPI_ASM_K3_PTRACE_H
#define _UAPI_ASM_K3_PTRACE_H

#include <linux/types.h>

#ifndef __ASSEMBLER__
struct user_regs_struct {
	__s64 r0;
	__s64 r1;
	__s64 r2;
	__s64 r3;
	__s64 r4;
	__s64 r5;
	__s64 r6;
	__s64 r7;
	__u16 epc;
	__u16 status;
	__u8 mode;
	__s32 orig_r0;
};
#endif

#endif /* _UAPI_ASM_K3_PTRACE_H */
