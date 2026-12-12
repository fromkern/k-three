/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef _ASM_K3_VMALLOC_H
#define _ASM_K3_VMALLOC_H

#include <asm/io.h>
#include <asm/page.h>

#if defined(CONFIG_MMU) || defined(CONFIG_HAVE_ARCH_HUGE_VMAP) || defined(CONFIG_HUGETLB_PAGE)
#error K3 Linux supports only NOMMU with base-page device mappings
#endif

/* linux/ioremap.h tests membership in this half-open address range.
 * ioremap() in arch/k3/lib/mmio.c reserves nine slots of nine pages each.
 * A slot can contain unmapped pages, so membership does not imply access.
 */
#define IOREMAP_START K3_IO_VIRTUAL_BASE
#define IOREMAP_END (IOREMAP_START + K3_IO_SLOTS * K3_IO_SLOT_PAGES * PAGE_SIZE)

/* Neither the huge-PTE PFN interface nor a binary page shift is valid for
 * the 729-cell leaf. Keep unsupported consumers visible at compile time.
 */
#define arch_vmap_pte_range_map_size(...) \
    ({ _Static_assert(0, "K3 has no huge PTE mapping interface"); })
#define arch_vmap_pte_supported_shift(...) \
    ({ _Static_assert(0, "K3 page size has no binary shift"); })

#endif
