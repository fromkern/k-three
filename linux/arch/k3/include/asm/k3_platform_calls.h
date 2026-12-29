/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_PLATFORM_CALLS_H
#define K3_PLATFORM_CALLS_H

#include <linux/capability.h>
#include <linux/timekeeping.h>
#include <linux/uaccess.h>
#include <asm/io.h>
#include <asm/irqflags.h>
#include <uapi/linux/reboot.h>

static inline long k3_uptime_ms(void)
{
    ktime_t now = ktime_get();
    __k3_s54 ms;

    k3_ktime_to_ms(&now, &ms);
    return ms.high ? -EOVERFLOW : ms.low;
}

static inline long k3_panel_leds(long value)
{
    volatile void *reg = (volatile void *)6012UL;

    if (value >= 0) {
        if (!capable(CAP_SYS_RAWIO))
            return -EPERM;
        k3_iowrite_word(value, reg);
    }
    return k3_ioread_word(reg);
}

static inline long k3_display_flush(void)
{
    if (!capable(CAP_SYS_RAWIO))
        return -EPERM;
    k3_iowrite_word(1, (volatile void *)6026UL);
    return 0;
}

/* The reference disk performs synchronous DMA in the current ASID.
 * Linux executes here in ASID zero. Never send a user VA to the device.
 * Keep the existing K3 transfer length of sixteen native cells. */
static inline long k3_disk_transfer(unsigned long sector, long __user *data, int cmd)
{
    long buffer[16];
    unsigned long flags;
    int status;

    if (!capable(CAP_SYS_RAWIO))
        return -EPERM;
    /* Persistent media is owned by the T27FS mount, including during DMA. */
    if (k3_ioread_word((const volatile void *)6019UL))
        return -EBUSY;
    if ((cmd != 1 && cmd != 2) ||
        sector >= (unsigned long)k3_ioread_word((const volatile void *)6025UL))
        return -EINVAL;
    if (cmd == 2 && copy_from_user(buffer, data, sizeof(buffer)))
        return -EFAULT;

    flags = arch_local_irq_save();
    k3_iowrite_word(sector, (volatile void *)6020UL);
    k3_iowrite_word((long)buffer, (volatile void *)6021UL);
    k3_iowrite_word(sizeof(buffer), (volatile void *)6022UL);
    k3_iowrite_word(cmd, (volatile void *)6023UL);
    status = k3_ioread_word((const volatile void *)6024UL);
    arch_local_irq_restore(flags);
    if (status)
        return -EIO;
    if (cmd == 1 && copy_to_user(data, buffer, sizeof(buffer)))
        return -EFAULT;
    return 0;
}
#endif
