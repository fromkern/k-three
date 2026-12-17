/* SPDX-License-Identifier: GPL-2.0-only */
#include <asm/uaccess.h>
#include <asm/k3_context.h>
#include <asm/k3_nofault.h>
#include <asm/irqflags.h>
#include <k3/uaccess.h>
static unsigned long user_asid;
/* Read with local IRQs excluded throughout the temporary alias lifetime. */
unsigned long k3_bound_user_asid(void)
{
    return user_asid;
}
void k3_uaccess_set_asid(unsigned long asid)
{
    if (asid >= 4294967295UL) __builtin_trap();
    unsigned long flags = arch_local_irq_save();
    user_asid = asid;
    arch_local_irq_restore(flags);
}
void k3_uaccess_revoke(unsigned long asid)
{
    unsigned long flags = arch_local_irq_save();
    if (user_asid == asid)
        user_asid = 0;
    arch_local_irq_restore(flags);
}
_Bool access_ok(const void *address, unsigned long count)
{
    unsigned long start = (unsigned long)address;
    if (!count) return 1;
    return user_asid != 0 && count - 1 <= 7625597484986UL - start;
}
static unsigned long copy(void *to, const void *from, unsigned long count, int operation)
{
    if (!count) return 0;
    unsigned long flags = arch_local_irq_save();
    unsigned long result = count;
    const void *user = operation ? to : from;
    if (count <= 3812798742493UL && access_ok(user, count)) {
        int left;
        if (operation == 2) left = k3t_clear_user(user_asid, (int)to, count);
        else if (operation) left = k3t_copy_to_user(user_asid, (int)to, (int)from, count);
        else left = k3t_copy_from_user((int)to, user_asid, (int)from, count);
        if (left < 0) __builtin_trap();
        result = (unsigned long)left;
    }
    arch_local_irq_restore(flags);
    return result;
}
unsigned long raw_copy_from_user(void *to, const void *from, unsigned long count)
{
    return copy(to, from, count, 0);
}
unsigned long raw_copy_to_user(void *to, const void *from, unsigned long count)
{
    return copy(to, from, count, 1);
}
unsigned long clear_user(void *to, unsigned long count)
{
    return copy(to, 0, count, 2);
}
