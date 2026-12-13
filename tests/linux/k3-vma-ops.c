/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/mm_types.h>
#include <asm/k3_vma_masks.h>
#include <asm/k3_folio_order.h>

int k3_vma_ops(void);
int k3_vma_ops(void)
{
    static struct vm_area_struct vma;
    vm_flags_t *flags = &vma.__vm_flags;
    k3_vm_store(flags, VM_NONE);
    unsigned long irq = arch_local_irq_save();
    for (int i = 0; i < 32; ++i)
        k3_vm_modify(flags, k3_vm_bit(i), VM_NONE);
    if (!arch_irqs_disabled()) return 1;
    arch_local_irq_restore(irq);
    if (vma.vm_flags.bits.words[0] != 3812798742493UL ||
        vma.vm_flags.bits.words[1] != 121) return 2;
    if (!k3_vm_all(&vma.vm_flags, VM_SPECIAL)) return 3;
    k3_vm_modify(flags, VM_MIXEDMAP, VM_COPY_ON_FORK);
    if (k3_vm_any(flags, VM_COPY_ON_FORK) || !k3_vm_any(flags, VM_MERGEABLE)) return 4;
    k3_vm_store(flags, k3_vm_join(VM_MAYEXEC, VM_MAYREAD));
    vm_flags_t active = k3_vm_permissions(flags);
    if (active.bits.words[0] != 10 || active.bits.words[1]) return 5;
    if (k3_vm_any(&active, VM_WRITE) || !k3_vm_all(&active, k3_vm_join(VM_READ, VM_EXEC))) return 6;
    if (k3_vm_any(flags, VM_ACCESS_FLAGS)) return 7;
    unsigned long meta = (1UL << 8) + (1UL << 26);
    for (unsigned int order = 0; order <= 21; ++order) {
        unsigned long value = k3_folio_with_order(meta + 13, order);
        if (k3_folio_order(value) != order || k3_folio_with_order(value, 0) != meta)
            return 8;
    }
    return 0;
}
