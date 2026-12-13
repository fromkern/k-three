/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_TRAP_H
#define K3_NATIVE_TRAP_H
#include <asm/ptrace.h>
#include <asm/signal.h>

/* Supervisor TRAP_REASON protocol. IRQ lines are dispatched separately. */
static inline int k3_trap_to_signal(int reason)
{
    switch (reason) {
    case 1: /* overflow */
    case 4: /* invalid shift */
        return SIGFPE;
    case 2: return SIGSEGV;
    case 3: return SIGILL;
    case 5: return SIGTRAP;
    default: __builtin_trap();
    }
}

void k3_show_registers(const struct pt_regs *regs);
void k3_kernel_die(const char *str, const struct pt_regs *regs, long err);
#endif
