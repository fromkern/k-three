/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/sched.h>
#include <linux/ptrace.h>
#include <linux/errno.h>
#include <asm/k3_ptrace_options.h>

int k3_ptrace_ops(void);
int k3_ptrace_ops(void)
{
    struct ptrace_peeksiginfo_args arg = { 0 };
    unsigned long off = 0;
    int nr = 0;
    bool shared = false;
    unsigned int base = PT_SEIZED | PT_PTRACED;
    unsigned int flags = base | PT_TRACE_FORK;
    if (!k3_ptrace_options_valid(PTRACE_O_MASK) ||
        !k3_ptrace_options_valid(PTRACE_O_TRACESECCOMP | PTRACE_O_EXITKILL))
        return 1;
    if (k3_ptrace_options_valid(2) || k3_ptrace_options_valid(1UL << 8) ||
        k3_ptrace_options_valid(2UL << 20) || k3_ptrace_options_valid(1UL << 26) ||
        k3_ptrace_options_valid(ULONG_MAX))
        return 2;
    flags = k3_ptrace_replace(flags, PTRACE_O_TRACEEXEC | PTRACE_O_SUSPEND_SECCOMP);
    if (flags != (base | PT_TRACE_EXEC | PT_SUSPEND_SECCOMP) ||
        k3_ptrace_replace(flags, 0) != base) return 3;
    if ((PTRACE_MODE_ATTACH_REALCREDS & PTRACE_MODE_FSCREDS) ||
        !(PTRACE_MODE_ATTACH_REALCREDS & PTRACE_MODE_ATTACH)) return 4;
    arg.flags.octets[0] = 1;
    arg.nr.octets[0] = 7;
    if (!k3_wire_put(arg.off.octets, 8, 0, 32, ULONG_MAX % 4294967296UL) ||
        !k3_wire_put(arg.off.octets, 8, 32, 32, ULONG_MAX / 4294967296UL)) return 5;
    if (k3_peek_args(&arg, &off, &nr, &shared) != 1 || off != ULONG_MAX ||
        nr != 7 || !shared) return 6;
    arg.off.octets[7] = 1;
    if (k3_peek_args(&arg, &off, &nr, &shared) != 0) return 7;
    arg.nr.octets[3] = 128;
    if (k3_peek_args(&arg, &off, &nr, &shared) != -EINVAL) return 8;
    arg.nr.octets[3] = 0;
    arg.flags.octets[0] = 2;
    if (k3_peek_args(&arg, &off, &nr, &shared) != -EINVAL) return 9;
    arg.flags.octets[0] = 0;
    arg.off.octets[7] = 256;
    if (k3_peek_args(&arg, &off, &nr, &shared) != -EINVAL) return 10;
    return 0;
}
