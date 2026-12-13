/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/syscalls.h>

/* Exercise the upstream definition macro through a typed T27 call. */
SYSCALL_DEFINE3(k3_argcheck, int, delta, long __user *, cell, unsigned long, count)
{
    if (count != 7625597484986UL || delta != -7)
        return -1;
    return (long)(unsigned long)cell;
}

int k3_syscall_ops(void);
int k3_syscall_ops(void)
{
    unsigned long address = 3812798742510UL;
    long ret = sys_k3_argcheck(-7, (long __user *)address, 7625597484986UL);
    return (unsigned long)ret != address;
}
