/* SPDX-License-Identifier: EUPL-1.2 */
#include <asm/tlb.h>
#include <linux/string.h>
#include <linux/highmem.h>

int k3_tlb_ops(void);
int k3_tlb_ops(void)
{
    static struct thread_info info;
    info.preempt_count = 0;
    k3_preempt_bind(&info);
    if (!nmi_uaccess_okay()) return 1;
    preempt_count_add(HARDIRQ_OFFSET);
    if (!nmi_uaccess_okay()) return 2;
    preempt_count_add(NMI_OFFSET);
    if (nmi_uaccess_okay()) return 3;
    preempt_count_sub(NMI_OFFSET);
    preempt_count_sub(HARDIRQ_OFFSET);
    static unsigned long from[731];
    static unsigned long to[731];
    from[0] = 31; from[730] = 31;
    to[0] = 57; to[730] = 57;
    for (int i = 1; i <= 729; ++i)
        from[i] = 7625597484986UL - i;
    copy_user_page(&to[1], &from[1], 729UL, (void *)0);
    for (int i = 1; i <= 729; ++i)
        if (to[i] != 7625597484986UL - i) return 5;
    clear_user_page(&to[1], 729UL, (void *)0);
    for (int i = 1; i <= 729; ++i)
        if (to[i] || from[i] != 7625597484986UL - i) return 6;
    if (to[0] != 57 || to[730] != 57 || from[0] != 31 || from[730] != 31) return 7;
    int evaluations = 0;
    int result = alloc_hooks(++evaluations);
    if (evaluations != 1 || result != 1) return 8;
    static struct folio folio;
    loff_t pos = { -1, 1 };
    if (k3_file_folio_offset(&folio, pos) != 728) return 9;
    pos.low = 730;
    if (k3_file_folio_offset(&folio, pos) != 1) return 10;
    return nmi_uaccess_okay() ? 0 : 4;
}
