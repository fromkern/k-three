/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_FMODE_H
#define K3_FMODE_H
#include <asm/k3_task_flags.h>
#include <asm/irqflags.h>

/* fmode_t is distinct from the numeric open(2) flags. File publication
 * and ownership follow the VFS rules. IRQ exclusion is for UP snapshots. */
struct k3_fmode { struct k3_task_flags bits; };

static inline fmode_t k3_fmode_bit(unsigned int pos)
{
    fmode_t mask = { };
    if (pos >= 30)
        __builtin_trap();
    mask.bits.words[pos / 27] = 1UL << (pos % 27);
    return mask;
}

static inline _Bool k3_fmode_has(const fmode_t *mode, fmode_t mask)
{
    return k3_task_flags_test(&mode->bits, &mask.bits);
}

static inline fmode_t k3_fmode_join(fmode_t a, fmode_t b)
{
    k3_task_flags_set(&a.bits, &b.bits);
    return a;
}

static inline void k3_fmode_replace(fmode_t *mode, fmode_t clear, fmode_t set)
{
    unsigned long irq = arch_local_irq_save();
    k3_task_flags_clear(&mode->bits, &clear.bits);
    k3_task_flags_set(&mode->bits, &set.bits);
    arch_local_irq_restore(irq);
}

static inline unsigned long k3_notify_mode(const fmode_t *mode)
{
    struct k3_task_flags snapshot;
    k3_task_flags_copy(&snapshot, &mode->bits);
    return snapshot.words[0] >> 25;
}

static inline fmode_t k3_open_fmode(unsigned int flags)
{
    unsigned int access = flags % 4U;
    fmode_t result = { };
    if (access == 0 || access == 2)
        result.bits.words[0] = 1;
    if (access == 1 || access == 2)
        result.bits.words[0] += 3;
    return result;
}

/* Decode Linux RWF_* wire positions exactly once, at the VFS boundary. */
static inline int k3_decode_rwf(int raw)
{
    if (raw < 0 || raw >= 512)
        return -1;
    int flags = 0;
    for (int pos = 0; raw; ++pos) {
        if (raw % 2)
            flags |= 1 << pos;
        raw /= 2;
    }
    return flags;
}
#endif
