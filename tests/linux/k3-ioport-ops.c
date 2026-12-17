/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/ioport.h>
#include <asm/k3_resource_range.h>
#include <asm/k3_page_units.h>

_Static_assert(sizeof(((struct resource *)0)->flags) == 2);
_Static_assert(!__builtin_types_compatible_p(typeof(((struct resource *)0)->flags), unsigned long));
_Static_assert(!__builtin_types_compatible_p(typeof(((struct resource *)0)->flags), struct k3_task_flags));
_Static_assert(IORESOURCE_BITS == 3280UL);
_Static_assert(IORESOURCE_REG == 26244UL);
_Static_assert(IORESOURCE_DMA_TYPE_MASK == 4);
_Static_assert(IORESOURCE_DMA_16BIT == 3);
_Static_assert(IORESOURCE_DMA_SPEED_MASK == 2916);
_Static_assert(IORESOURCE_DMA_TYPEB == 2187);
_Static_assert(IORESOURCE_DMA_TYPEF == IORESOURCE_DMA_SPEED_MASK);
_Static_assert(IORESOURCE_MEM_TYPE_MASK == 108);
_Static_assert(IORESOURCE_MEM_8AND16BIT == 81);
_Static_assert(IORESOURCE_MEM_32BIT == IORESOURCE_MEM_TYPE_MASK);

static const struct resource top_io = {
    .start = 7625597484986UL,
    .end = 7625597484986UL,
    .flags = K3_RESOURCE_INIT(IORESOURCE_IO | IORESOURCE_IO_SPARSE, 1UL << 4)
};

int k3_ioport_ops(void);
int k3_ioport_ops(void)
{
    struct resource outer = DEFINE_RES_MEM(3812798742492UL, 8UL);
    struct resource inner = DEFINE_RES(3812798742494UL, 3UL, IORESOURCE_SYSTEM_RAM | IORESOURCE_MEM_NONPOSTED);
    struct resource reg = DEFINE_RES_REG(3812798742494UL, 3UL);
    struct resource irq = DEFINE_RES_IRQ(7);
    struct resource out = { };
    if (resource_type(&inner) != IORESOURCE_MEM || resource_ext_type(&inner) != IORESOURCE_SYSRAM) return 1;
    if (resource_type(&reg) != IORESOURCE_REG || resource_contains(&outer, &reg)) return 2;
    if (!resource_contains(&outer, &inner) || resource_contains(&inner, &outer)) return 3;
    if (!resource_intersection(&outer, &inner, &out) || resource_size(&out) != 3) return 4;
    if (!resource_union(&inner, &outer, &out) || resource_size(&out) != 8) return 5;
    k3_resource_set(&inner.flags, IORESOURCE_UNSET);
    if (resource_contains(&outer, &inner) || !__resource_contains_unbound(&outer, &inner)) return 6;
    k3_resource_clear(&inner.flags, IORESOURCE_UNSET);
    k3_resource_set(&outer.flags, IORESOURCE_UNSET);
    if (resource_contains(&outer, &inner)) return 7;
    if (k3_resource_select(&inner.flags, IORESOURCE_BITS) != IORESOURCE_MEM_NONPOSTED) return 8;
    k3_resource_set(&irq.flags, k3_resource_low(IORESOURCE_IRQ_SHAREABLE | IORESOURCE_IRQ_LOWLEVEL));
    k3_resource_set(&irq.flags, IORESOURCE_BUSY);
    unsigned long state = arch_local_irq_save();
    irqresource_disabled(&irq, 7625597484986UL);
    int disabled = arch_irqs_disabled();
    arch_local_irq_restore(state);
    if (!disabled || irq.start != 7625597484986UL || irq.end != irq.start) return 9;
    if (resource_type(&irq) != IORESOURCE_IRQ || resource_size(&irq) != 1) return 10;
    if (irq.flags.bits.words[1] != 93UL || k3_resource_select(&irq.flags, IORESOURCE_BITS) != 108) return 11;
    k3_resource_set(&irq.flags, k3_resource_join(IORESOURCE_EXCLUSIVE, IORESOURCE_AUTO));
    if (irq.flags.bits.words[1] != 121UL) return 12;
    k3_resource_set(&inner.flags, k3_resource_low(IORESOURCE_SYSRAM_MERGEABLE));
    if (inner.flags.bits.words[1] || !k3_resource_any(&inner.flags, k3_resource_bit(26))) return 13;
    if (resource_overlaps(&irq, &inner) || resource_union(&irq, &inner, &out)) return 14;
    outer.start = 0;
    outer.end = 7625597484986UL;
    __k3_u54 span = k3_resource_size_wide(&outer);
    if (span.high != 1 || span.low) return 15;
    if (resource_type(&top_io) != IORESOURCE_IO || !k3_resource_any(&top_io.flags, IORESOURCE_BUSY)) return 16;
    if (k3_resource_select(&top_io.flags, IORESOURCE_BITS) != 9 || !resource_overlaps(&top_io, &irq)) return 17;
    struct resource dma = DEFINE_RES(12, 1, IORESOURCE_DMA | IORESOURCE_DMA_TYPEB | IORESOURCE_DMA_16BIT);
    if (resource_type(&dma) != IORESOURCE_DMA) return 18;
    if (k3_resource_select(&dma.flags, IORESOURCE_DMA_SPEED_MASK) != IORESOURCE_DMA_TYPEB) return 19;
    if (k3_resource_select(&dma.flags, IORESOURCE_DMA_TYPE_MASK) != IORESOURCE_DMA_16BIT) return 20;
    unsigned long start=0, end=0;
    if (!k3_resource_pages(0,10460353203UL,&start,&end) || start || end!=ULONG_MAX) return 21;
    if (!k3_resource_pages(10460353202UL,1,&start,&end) ||
        start!=7625597484258UL || end!=ULONG_MAX) return 22;
    if (k3_resource_pages(10,0,&start,&end) ||
        k3_resource_pages(10460353202UL,2,&start,&end) ||
        k3_resource_pages(10460353203UL,1,&start,&end) ||
        start!=7625597484258UL || end!=ULONG_MAX) return 23;
    k3_resource_flags_t both=k3_resource_join(k3_resource_low(IORESOURCE_SYSTEM_RAM),IORESOURCE_BUSY);
    if (!k3_resource_all(&both,both) || k3_resource_all(&both,IORESOURCE_EXCLUSIVE) ||
        k3_resource_all(&both,k3_resource_low(IORESOURCE_IO))) return 24;
    if (k3_pages_to_kib(1) || k3_pages_to_kib(2)!=1 ||
        k3_pages_to_kib(1024)!=729 || k3_pages_to_kib(ULONG_MAX)!=5428770084526UL) return 25;
    return 0;
}
