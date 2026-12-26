/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _ASM_K3_TICK_H
#define _ASM_K3_TICK_H
#include <asm/io.h>
#include <linux/errno.h>

/* Reference VM timer protocol. Intervals count fetched instructions,
 * including IRQ handlers. The control register uses protocol codes,
 * not a bitmap of native Linux flags. */
#define K3_TIMER_INTERVAL ((volatile void *)6006UL)
#define K3_TIMER_CONTROL  ((volatile void *)6007UL)

static inline int k3_tick_stop(void)
{
    /* Drop any edge from the previous owner before changing periods. */
    k3_iowrite_word(2, K3_TIMER_CONTROL);
    k3_iowrite_word(0, K3_TIMER_INTERVAL);
    return k3_ioread_word(K3_TIMER_CONTROL) == 0 &&
           k3_ioread_word(K3_TIMER_INTERVAL) == 0 ? 0 : -EIO;
}

static inline int k3_tick_start(unsigned long interval)
{
    int state;

    if (!interval || interval > 3812798742493UL)
        return -EINVAL;
    if (k3_tick_stop())
        return -EIO;
    k3_iowrite_word(interval, K3_TIMER_INTERVAL);
    if ((unsigned long)k3_ioread_word(K3_TIMER_INTERVAL) != interval)
        return -EIO;
    k3_iowrite_word(1, K3_TIMER_CONTROL);
    state = k3_ioread_word(K3_TIMER_CONTROL);
    if (state == 1 || state == 9)
        return 0;
    k3_tick_stop();
    return -EIO;
}
#endif
