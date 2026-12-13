/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_IOPORT_H
#define K3_IOPORT_H
#include <asm/k3_task_flags.h>
#include <asm/irqflags.h>

/* Resource positions 0..31 use the task flag publication primitives.
 * Tree mutation still requires the resource lock. Low selectors are
 * native masks so resource_type() and bus comparisons stay scalar.
 * A resource's complete flags can never be a scalar.
 *
 * PCI sysfs uses numeric binary flag positions. Never export the cells
 * directly. The PCI boundary needs its own conversion before enabling it.
 */
typedef struct { struct k3_task_flags bits; } k3_resource_flags_t;

#define K3_RESOURCE_INIT(low, high) { .bits = { .words = { (low), (high) } } }

static inline k3_resource_flags_t k3_resource_low(unsigned long low)
{
    k3_resource_flags_t value = K3_RESOURCE_INIT(low, 0);
    return value;
}

static inline k3_resource_flags_t k3_resource_bit(unsigned int bit)
{
    k3_resource_flags_t value = { };
    if (bit >= 32)
        __builtin_trap();
    value.bits.words[bit / 27] = 1UL << (bit % 27);
    return value;
}

static inline void k3_resource_set(k3_resource_flags_t *dst, k3_resource_flags_t mask)
{
    k3_task_flags_set(&dst->bits, &mask.bits);
}

static inline void k3_resource_clear(k3_resource_flags_t *dst, k3_resource_flags_t mask)
{
    k3_task_flags_clear(&dst->bits, &mask.bits);
}

static inline k3_resource_flags_t k3_resource_join(k3_resource_flags_t a,
                                                    k3_resource_flags_t b)
{
    k3_resource_set(&a, b);
    return a;
}

static inline _Bool k3_resource_any(const k3_resource_flags_t *src, k3_resource_flags_t mask)
{
    return k3_task_flags_test(&src->bits, &mask.bits);
}

static inline unsigned long k3_resource_select(const k3_resource_flags_t *src,
                                               unsigned long mask)
{
    struct k3_task_flags snapshot;
    k3_task_flags_copy(&snapshot, &src->bits);
    return snapshot.words[0] & mask;
}

/* Two adjacent Boolean trits encode the four bus alternatives. */
#define K3_IO_PAIR(n) ((1UL << (n)) | (1UL << ((n) + 1)))
#define IORESOURCE_BITS ((K3_IO_PAIR(0) | K3_IO_PAIR(2)) | (K3_IO_PAIR(4) | K3_IO_PAIR(6)))
#define IORESOURCE_TYPE_BITS (K3_IO_PAIR(8) | K3_IO_PAIR(10) | (1UL << 12))
#define IORESOURCE_IO (1UL << 8)
#define IORESOURCE_MEM (1UL << 9)
#define IORESOURCE_REG (IORESOURCE_IO | IORESOURCE_MEM)
#define IORESOURCE_IRQ (1UL << 10)
#define IORESOURCE_DMA (1UL << 11)
#define IORESOURCE_BUS (1UL << 12)
#define IORESOURCE_PREFETCH (1UL << 13)
#define IORESOURCE_READONLY (1UL << 14)
#define IORESOURCE_CACHEABLE (1UL << 15)
#define IORESOURCE_RANGELENGTH (1UL << 16)
#define IORESOURCE_SHADOWABLE (1UL << 17)
#define IORESOURCE_SIZEALIGN (1UL << 18)
#define IORESOURCE_STARTALIGN (1UL << 19)
#define IORESOURCE_MEM_64 (1UL << 20)
#define IORESOURCE_WINDOW (1UL << 21)
#define IORESOURCE_MUXED (1UL << 22)
/* Position 23 is reserved. */
#define IORESOURCE_SYSRAM (1UL << 24)
#define IORESOURCE_EXT_TYPE_BITS IORESOURCE_SYSRAM
#define IORESOURCE_SYSRAM_DRIVER_MANAGED (1UL << 25)
#define IORESOURCE_SYSRAM_MERGEABLE (1UL << 26)
#define IORESOURCE_EXCLUSIVE k3_resource_bit(27)
#define IORESOURCE_DISABLED k3_resource_bit(28)
#define IORESOURCE_UNSET k3_resource_bit(29)
#define IORESOURCE_AUTO k3_resource_bit(30)
#define IORESOURCE_BUSY k3_resource_bit(31)
#endif
