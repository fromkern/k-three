/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_NOFAULT_H
#define K3_NOFAULT_H
#include <asm/irqflags.h>
#include <k3/uaccess.h>
#include <k3/page.h>

int k3_guarded_store(void *dst, int value);
unsigned long k3_bound_user_asid(void);

/* Kernel buffers must be RAM and must not intersect the temporary
 * user-copy window. A RAM read of an unbacked page returns zero. A
 * store can allocate and needs recovery even after translation. */
static inline int k3_nofault_cell(void *dst, const void *src, int user_read, int user_write)
{
    unsigned long flags = arch_local_irq_save();
    int result = -14;
    int mapped = 0;
    int pa;
    int alias;
    if (k3t_read(21)) goto done;
    if (user_read || user_write) {
        int asid = k3_bound_user_asid();
        int page;
        int addr = user_write ? (int)dst : (int)src;
        if (!asid || !k3t_translate(asid, addr, user_write ? 10 : 9, &pa))
            goto done;
        if (!k3t_pfn_to_addr(k3t_addr_to_pfn(pa), &page))
            goto done;
        alias = K3_NATIVE_UACCESS_WINDOW + k3t_page_offset(pa);
        if (!k3t_map(0, K3_NATIVE_UACCESS_WINDOW, page, user_write ? 2 : 1))
            goto done;
        mapped = 1;
        if (user_write) dst = (void *)alias;
        else src = (const void *)alias;
    }
    if (!user_read && (unsigned long)src - K3_NATIVE_UACCESS_WINDOW < K3_NATIVE_PAGE_WORDS)
        goto done;
    if (!user_write && (unsigned long)dst - K3_NATIVE_UACCESS_WINDOW < K3_NATIVE_PAGE_WORDS)
        goto done;
    if (k3t_translate(0, (int)src, 1, &pa) && k3t_translate(0, (int)dst, 2, &pa))
        result = k3_guarded_store(dst, *(const volatile int *)src);
done:
    if (mapped && !k3t_unmap(0, K3_NATIVE_UACCESS_WINDOW))
        __builtin_trap();
    arch_local_irq_restore(flags);
    return result;
}

static inline int k3_nofault_copy(void *dst, const void *src, unsigned long count,
                                 int user_read, int user_write)
{
    if (count && (count - 1 > (0UL - 1UL) - (unsigned long)src ||
                  count - 1 > (0UL - 1UL) - (unsigned long)dst))
        return -14;
    while (count) {
        if (k3_nofault_cell(dst, src, user_read, user_write))
            return -14;
        dst++;
        src++;
        count--;
    }
    return 0;
}
#endif
