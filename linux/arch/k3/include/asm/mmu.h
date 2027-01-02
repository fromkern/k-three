/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * arch/k3/include/asm/mmu.h
 *
 * NOMMU memory context definition for K-Three.
 */

#ifndef _ASM_K3_MMU_H
#define _ASM_K3_MMU_H
#ifdef __K3_NATIVE_T27__
#include <asm/pgtable.h>
#endif

typedef struct {
    unsigned long end_brk;
#ifdef __K3_NATIVE_T27__
    pgd_t root;
    /* dup_mm copies the parent before mm_init. A copy owns no ASID. */
    void *owner;
#ifdef CONFIG_K3_INITRAMFS
    struct k3_user_image *image;
#endif
#endif
} mm_context_t;

#endif /* _ASM_K3_MMU_H */
