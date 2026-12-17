// SPDX-License-Identifier: EUPL-1.2
#include <linux/string.h>
#include <asm/k3_page_units.h>
#include <linux/sched.h>
#include <linux/mman.h>
#include <linux/mm_inline.h>
#include <linux/hugetlb.h>
#include <linux/scatterlist.h>
#include "../../../mm/internal.h"

int k3_mman_ops(void);
int k3_mman_ops(void)
{
    unsigned long start = 1;
    if (k3_random_page_count(&start, 727) || start != 1 ||
        k3_random_page_count(&start, 728 + 2 * PAGE_SIZE) != 2 || start != PAGE_SIZE)
        return 20;
    start = ULONG_MAX;
    if (k3_random_page_count(&start, ULONG_MAX) || start != ULONG_MAX)
        return 21;
    start = ULONG_MAX - 2 * PAGE_SIZE;
    if (k3_random_page_count(&start, ULONG_MAX) != 1 || start != ULONG_MAX - 1457)
        return 22;
    static struct folio f;
    unsigned long left, right;
    f.mapping = (struct address_space *)1UL;
    if (folio_test_anon(&f) || (unsigned long)folio_raw_mapping(&f) != 1) return 14;
    f.mapping = (struct address_space *)ULONG_MAX;
    if (folio_test_anon(&f) || (unsigned long)folio_raw_mapping(&f) != ULONG_MAX) return 15;
    if (!k3_buddy_pfns(9, 1, &left, &right) || left != 12 || right != 15 ||
        !k3_buddy_pfns(12, 1, &left, &right) || left != 9 || right != 15 ||
        !k3_buddy_pfns(15, 1, &left, &right) || left != 9 || right != 12 ||
        !k3_buddy_pfns(K3_TOTAL_PAGES-1, 0, &left, &right) ||
        left != K3_TOTAL_PAGES-3 || right != K3_TOTAL_PAGES-2 ||
        k3_buddy_pfns(10, 1, &left, &right) || k3_buddy_pfns(0, 21, &left, &right) ||
        k3_buddy_pfns(K3_TOTAL_PAGES, 0, &left, &right)) return 16;
    static struct scatterlist sg;
    static struct sg_dma_page_iter iter;
    if (huge_page_shift(NULL) != 6 || k3_huge_page_down(728) ||
        k3_huge_page_down(729) != 729 || k3_huge_page_down(ULONG_MAX) != ULONG_MAX - 728)
        return 9;
    sg_mark_end(&sg);
    sg_assign_page(&sg, (struct page *)ULONG_MAX);
    if (!sg_is_last(&sg) || sg_is_chain(&sg) || (unsigned long)sg_page(&sg) != ULONG_MAX)
        return 10;
    sg_chain(&sg, 1, (struct scatterlist *)1UL);
    sg_unmark_end(&sg);
    if (sg_is_last(&sg) || !sg_is_chain(&sg) || (unsigned long)sg_chain_ptr(&sg) != 1)
        return 11;
    sg_mark_end(&sg);
    sg_unmark_end(&sg);
    if (sg_is_chain(&sg) || sg_is_last(&sg)) return 12;
    iter.base.sg = &sg;
    iter.base.sg_pgoffset = 2;
    sg_dma_address(&sg) = ULONG_MAX - 1458;
    if (sg_page_iter_dma_address(&iter) != ULONG_MAX) return 13;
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
