/* SPDX-License-Identifier: GPL-2.0-only */
#include <asm/pgtable.h>
#include <asm/irqflags.h>
#include <k3/control.h>
int k3_pte_make(unsigned long pfn,pgprot_t protection,pte_t *out)
{
    if(!out || pfn>=10460353203UL || protection>15UL) return 0;
    out->native=pfn*729UL+16UL+protection;
    return 1;
}
int k3_pte_apply(unsigned long asid,unsigned long address,const pte_t *entry)
{
    if(!entry || asid>=4294967295UL || address%729UL) return 0;
    unsigned long value=entry->native;
    unsigned long tag=value%729UL;
    if(tag<16UL || tag>31UL) return 0;
    unsigned long physical=value-tag;
    unsigned long flags=arch_local_irq_save();
    int result=k3t_map(asid,(int)address,(int)physical,(int)(tag-16UL));
    arch_local_irq_restore(flags);
    return result;
}
int k3_pte_remove(unsigned long asid,unsigned long address)
{
    if(asid>=4294967295UL || address%729UL) return 0;
    unsigned long flags=arch_local_irq_save();
    int result=k3t_unmap(asid,(int)address);
    arch_local_irq_restore(flags);
    return result;
}
