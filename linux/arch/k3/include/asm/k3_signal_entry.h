/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_SIGNAL_ENTRY_H
#define K3_SIGNAL_ENTRY_H
#include <asm/ptrace.h>
#include <asm/signal.h>

int k3_signal_user_sp(unsigned long *sp);

/* The software prefix and saved control registers are separate on T27.
 * The signal layer owns mask publication via set_current_blocked().
 */
int k3_pack_sigcontext(struct sigcontext *out, const struct k3_exception_frame *frame,
                       unsigned long pc, int sp, const sigset_t *mask);
int k3_unpack_sigcontext(struct k3_exception_frame *frame, sigset_t *mask,
                         const struct sigcontext *context);
int k3_save_user_sigcontext(struct sigcontext __user *dst,
                           const struct k3_exception_frame *frame, const sigset_t *mask);
int k3_restore_user_sigcontext(struct k3_exception_frame *frame, sigset_t *mask,
                              const struct sigcontext __user *src);
#endif
