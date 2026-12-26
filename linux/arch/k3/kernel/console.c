// SPDX-License-Identifier: EUPL-1.2
/* Raw UART console for the UP K3 profile without the tty layer. */
#include <linux/init.h>
#include <linux/fs.h>
#include <linux/major.h>
#include <linux/sched/signal.h>
#include <linux/uaccess.h>
#include <asm/k3_boot_uart.h>
#include <asm/k3_open.h>

#ifndef CONFIG_TTY
static ssize_t k3_console_read(struct file *file, char __user *buf,
                               size_t count, loff_t *pos)
{
    size_t done = 0;

    /* The UART has no receive IRQ. Poll with IRQs enabled and yield on
     * demand. A full timer tick can take millions of guest instructions.
     * Read the native data register directly so -1 stays distinct from
     * every octet, including NUL and 255. */
    while (done < count) {
        int ch = k3_ioread_word(K3_BOOT_UART_DATA);

        if (ch < 0) {
            if (done)
                break;
            if (k3_abi_has(file->f_flags, O_NONBLOCK))
                return -EAGAIN;
            if (signal_pending(current))
                return -EINTR;
            cond_resched();
            continue;
        }
        if (put_user(ch, buf + done))
            return done ? (ssize_t)done : -EFAULT;
        ++done;
    }
    return done;
}

static ssize_t k3_console_write(struct file *file, const char __user *buf,
                                size_t count, loff_t *pos)
{
    char cells[81];
    size_t done = 0;

    while (done < count) {
        size_t n = count - done;
        if (n > sizeof(cells))
            n = sizeof(cells);
        if (copy_from_user(cells, buf + done, n))
            return done ? (ssize_t)done : -EFAULT;
        k3_boot_write(NULL, cells, n);
        done += n;
    }
    return done;
}

static const struct file_operations k3_console_ops = {
    .open = stream_open,
    .read = k3_console_read,
    .write = k3_console_write,
};

static int __init k3_console_init(void)
{
    return __register_chrdev(TTYAUX_MAJOR, 1, 1, "k3-uart", &k3_console_ops);
}
device_initcall(k3_console_init);
#endif
