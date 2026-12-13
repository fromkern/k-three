/*
 * arch/k3/include/asm/ptrace.h
 *
 * User and kernel register context for the K-Three balanced ternary processor.
 */

#ifndef _ASM_K3_PTRACE_H
#define _ASM_K3_PTRACE_H

#ifndef __K3_NATIVE_T27__
/* Host-only k3linux diagnostic snapshot. These host storage types are not the
 * native Linux C ABI and are never included in native preprocessing. */
#include <stdint.h>

/*
 * Saved processor registers during trap / interrupt entry.
 * Conforms to the K-Three calling convention and context switch frame.
 */
struct pt_regs {
    int64_t r0;     /* Arg 0 / Return value / Syscall number */
    int64_t r1;     /* Arg 1 / Secondary return */
    int64_t r2;     /* Arg 2 */
    int64_t r3;     /* Scratch / Local */
    int64_t r4;     /* Scratch / Thread Return Stack Pointer */
    int64_t r5;     /* Scratch / Call Target Register */
    int64_t r6;     /* Link Register / Return Address */
    int64_t r7;     /* Data Stack Pointer */

    uint64_t epc;       /* Exception Program Counter (saved_pc) */
    uint64_t status;    /* CPU status flags */
    uint8_t  mode;      /* Saved privilege mode (0 = Kernel, 1 = User) */
    int64_t  orig_r0;   /* Original r0 before syscall dispatch */
};

#else
/* The register prefix shared by entry.S and the native boot harness:
 * r0..r6 are pushed in that order, so r6 is at the current SP. The CPU saves
 * PC, user SP, mode and IRQ state in the supervisor control context, outside this prefix.
 * This is not the binary UAPI user_regs_struct layout.
 */
struct pt_regs {
    int r6;
    int r5;
    int r4;
    int r3;
    int r2;
    int r1;
    int r0;
};
/* Only trap entry constructs a complete exception frame. user_mode takes
 * its register prefix, never a standalone register dump. Read the snapshot
 * so a subsequent trap cannot change the origin of an earlier fault. */
struct k3_exception_frame {
    struct pt_regs regs;
    unsigned long saved_mode;
};
static inline _Bool user_mode(const struct pt_regs *regs)
{
    const struct k3_exception_frame *frame = (const struct k3_exception_frame *)regs;
    if (frame->saved_mode > 1UL)
        __builtin_trap();
    return frame->saved_mode == 1UL;
}
#endif /* host snapshot / native software frame */
#endif /* _ASM_K3_PTRACE_H */
