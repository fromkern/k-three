/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _ASM_K3_IO_H
#define _ASM_K3_IO_H
#ifndef __K3_NATIVE_T27__
#include "host/io.h"
#else
#ifdef CONFIG_SMP
#error Native reference MMIO mapping requires one serialized executor
#endif
#include <asm/pgtable.h>
#define K3_IO_VIRTUAL_BASE 387420489UL
#define K3_IO_SLOTS 9
#define K3_IO_SLOT_PAGES 9
/* Counts/offsets are native words. Mappings are supervisor R/W, never X/USER.
 * Allocation failure returns null. Callers must preserve mapping ownership and
 * serialize external MMU changes for the lifetime of each mapping. */
void *ioremap(unsigned long physical, unsigned long words);
void iounmap(void *address);
int ioremap_page_range(unsigned long start,unsigned long end,unsigned long physical,pgprot_t protection);
int vmap_page_range(unsigned long start,unsigned long end,unsigned long physical,pgprot_t protection);
int k3_ioread_word(const volatile void *address);
void k3_iowrite_word(int value, volatile void *address);
/* Explicit single-register binary interoperability boundaries. Each access
 * still transfers one native cell; values must fit the declared device format.
 * These scalar results are not aliases of Linux binary-field aggregates. */
unsigned char readb(const volatile void *address);
unsigned short readw(const volatile void *address);
unsigned long readl(const volatile void *address);
void writeb(unsigned char value, volatile void *address);
void writew(unsigned short value, volatile void *address);
void writel(unsigned long value, volatile void *address);
#define readb_relaxed readb
#define readw_relaxed readw
#define readl_relaxed readl
#define writeb_relaxed writeb
#define writew_relaxed writew
#define writel_relaxed writel
/* The ISA has no port-I/O space. Binary64 register protocols need an explicit
 * multiword codec, not a scalar alias or two unrelated MMIO side effects. */
#define inb(...) ({ _Static_assert(0,"K3 has no port I/O"); 0; })
#define inw(...) ({ _Static_assert(0,"K3 has no port I/O"); 0; })
#define inl(...) ({ _Static_assert(0,"K3 has no port I/O"); 0; })
#define outb(...) inb(__VA_ARGS__)
#define outw(...) inw(__VA_ARGS__)
#define outl(...) inl(__VA_ARGS__)
#define readq(...) ({ _Static_assert(0,"binary64 MMIO requires an explicit codec"); 0; })
#define writeq(...) readq(__VA_ARGS__)
#endif
#endif
