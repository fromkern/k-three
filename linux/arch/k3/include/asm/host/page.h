/* SPDX-License-Identifier: Apache-2.0 */
/*
 * arch/k3/include/asm/page.h
 *
 * Reference simulator page definitions. This is not a Linux page ABI.
 */

#ifndef _K3_HOST_PAGE_H
#define _K3_HOST_PAGE_H

/*
 * Ternary Page Size: 3^6 = 729 words (2187 trytes).
 *
 * Historical bootstrap layout (not an execution or memory limit):
 *   Page 0: 0000..0728 (Kernel Code & Drivers)
 *   Page 1: 0729..1457 (Kernel Data & Kernel Stack)
 *   Pages 2..8: 1458..6560 (Userspace Process Space)
 */
#define K3_PAGE_TRITS       6 /* log base 3, not a C bit shift */
#define K3_PAGE_SIZE        729     /* 3^6 words */
#define K3_PAGE_DOWN(addr)   ((addr) / K3_PAGE_SIZE * K3_PAGE_SIZE)

#define K3_TOTAL_PAGES      (K3_VM_MEMORY_WORDS / K3_PAGE_SIZE) /* 9 pages in base mode */
#define K3_EXT_TOTAL_PAGES  (K3_ADDRESS_SPACE_WORDS / K3_PAGE_SIZE)

#define PAGE_SIZE           K3_PAGE_SIZE
/* No binary PAGE_SHIFT/PAGE_MASK can express a 729-word page. Upstream Linux
 * needs a separate C byte/page ABI; using this header there is incomplete. */

#define PAGE_ALIGN(addr)    ((((addr) + K3_PAGE_SIZE - 1) / K3_PAGE_SIZE) * K3_PAGE_SIZE)

#endif /* _K3_HOST_PAGE_H */
