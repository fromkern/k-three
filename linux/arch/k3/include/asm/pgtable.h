/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _ASM_K3_PGTABLE_H
#define _ASM_K3_PGTABLE_H
#ifndef __K3_NATIVE_T27__
#include "host/pgtable.h"
#else
#ifdef CONFIG_MMU
#error Linux page-table traversal is not integrated with the native reference MMU
#endif
/* Protection values are the explicitly defined MMU-control protocol, not native
 * logical-flag masks. A leaf descriptor stores PFN*729 + 16 + permissions;
 * zero denotes absence. No binary PAGE_SHIFT/mask or folded walker is implied.
 */
typedef unsigned long pgprot_t;
typedef struct { unsigned long native; } pte_t;
/* Reference roots identify a hardware-managed ASID, not a fabricated flat map. */
typedef struct { unsigned long asid; } pgd_t;
/* A page-table backing page is distinct from a hardware ASID root. */
struct page;
typedef struct page *pgtable_t;
typedef struct k3_p4d p4d_t;
typedef struct k3_pud pud_t;
typedef struct k3_pmd pmd_t;
#define pgprot_val(prot) (prot)
#define __pgprot(value) ((unsigned long)(value))
#define PAGE_NONE 0UL
#define PAGE_SHARED 11UL
#define PAGE_COPY 9UL
#define PAGE_READONLY 9UL
#define PAGE_KERNEL 3UL
/* The sequential cacheless reference executor needs no memory-type conversion. */
#define pgprot_noncached(prot) (prot)
int k3_pte_make(unsigned long pfn,pgprot_t protection,pte_t *out);
int k3_pte_apply(unsigned long asid,unsigned long address,const pte_t *entry);
int k3_pte_remove(unsigned long asid,unsigned long address);
#endif
#endif
