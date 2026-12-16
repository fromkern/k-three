// SPDX-License-Identifier: EUPL-1.2
#include <linux/string.h>
#include <linux/sched.h>
#include <linux/mman.h>
#include <linux/mm_inline.h>

int k3_mman_ops(void);
int k3_mman_ops(void)
{
    if (LEGACY_MAP_MASK != 2080897331UL || MAP_HUGE_16GB != 2281701376UL)
        return 5;
    if (arch_validate_prot(16, 0) || arch_validate_prot(7625597484986UL, 0))
        return 1;
    for (unsigned p = 0; p < 16; ++p) {
        vm_flags_t v = calc_vm_prot_bits(p, 0);
        if (!arch_validate_prot(p, 0) || v.bits.words[1] ||
            v.bits.words[0] != p % 2 + 3 * (p / 2 % 2) + 9 * (p / 4 % 2))
            return 2;
    }
    for (unsigned p = 0; p < 8; ++p) {
        unsigned long flags = MAP_PRIVATE + (p%2)*256 + (p/2%2)*8192 + (p/4)*524288;
        vm_flags_t v = calc_vm_flag_bits(NULL, flags);
        if (v.bits.words[1] || v.bits.words[0] !=
            (p%2)*6561UL + (p/2%2)*1594323UL + (p/4)*94143178827UL)
            return 3;
    }
    vm_flags_t wx = k3_vm_join(VM_WRITE, VM_EXEC);
    if (!k3_mdwe_denied(VM_NONE, VM_EXEC) || !k3_mdwe_denied(VM_EXEC, wx) ||
        k3_mdwe_denied(VM_EXEC, VM_EXEC) || k3_mdwe_denied(VM_READ, VM_WRITE))
        return 4;
    static struct vm_area_struct area;
    static struct file file;
    if (!vma_has_recency(&area)) return 6;
    k3_vm_store(&area.__vm_flags, VM_SEQ_READ);
    if (vma_has_recency(&area)) return 7;
    k3_vm_store(&area.__vm_flags, VM_RAND_READ);
    if (vma_has_recency(&area)) return 8;
    k3_vm_store(&area.__vm_flags, VM_READ);
    area.vm_file = &file;
    file.f_mode = FMODE_READ;
    if (!vma_has_recency(&area)) return 9;
    file.f_mode = k3_fmode_join(FMODE_READ, FMODE_NOREUSE);
    if (vma_has_recency(&area)) return 10;
    return 0;
}
