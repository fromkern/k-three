// SPDX-License-Identifier: EUPL-1.2
/* Raw UART console for the UP K3 profile without the tty layer. */
#include <linux/init.h>
#include <linux/fs.h>
#include <linux/major.h>
#include <linux/sched/signal.h>
#include <linux/uaccess.h>
#include <asm/k3_boot_uart.h>
#include <asm/k3_open.h>
#include <uapi/asm/k3_process.h>
#include <uapi/asm/k3_console.h>

#ifndef CONFIG_TTY
/* Single UART, UP. Hold a pid reference across exits and PID reuse.
 * Only the init console can hand input to a group in its own session. */
static struct pid *foreground, *owner;

static bool console_controller(void)
{
    return is_global_init(current) || task_tgid(current) == owner;
}
static int pending[243];
static unsigned int head, used;

static long k3_console_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
    int __user *address = (int __user *)arg;
    struct task_struct *member;
    struct pid *group, *previous, *old_owner = NULL;
    int nr;

    if (cmd == K3_TIOCGPGRP) {
        nr = foreground ? pid_vnr(foreground) : 0;
        return put_user(nr, address);
    }
    if (cmd != K3_TIOCSPGRP && cmd != K3_TIOCSOWNER)
        return -ENOIOCTLCMD;
    if (!console_controller() || (cmd == K3_TIOCSOWNER && !is_global_init(current)))
        return -EPERM;
    if (get_user(nr, address))
        return -EFAULT;
    if (nr <= 0)
        return -EINVAL;
    group = find_get_pid(nr);
    if (!group)
        return -ESRCH;
    rcu_read_lock();
    if (cmd == K3_TIOCSOWNER) {
        member = pid_task(group, PIDTYPE_PID);
        if (member && (task_pgrp(member) != group ||
                       (member != current && rcu_dereference(member->real_parent) != current)))
            member = NULL;
    } else {
        member = pid_task(group, PIDTYPE_PGID);
    }
    if (!member || task_session(member) != task_session(current)) {
        rcu_read_unlock();
        put_pid(group);
        return -EPERM;
    }
    rcu_read_unlock();
    local_irq_disable();
    previous = foreground;
    foreground = group;
    if (cmd == K3_TIOCSOWNER) {
        old_owner = owner;
        owner = nr == 1 ? NULL : get_pid(group);
    }
    local_irq_enable();
    put_pid(previous);
    put_pid(old_owner);
    return 0;
}

/* With PID 1 as parent Linux considers the child groups orphaned and
 * discards SIGTSTP and SIGTTIN. The raw console uses SIGSTOP instead.
 * Preserve typed data while polling for signals during a blocking wait. */
void k3_console_poll(void);
void k3_console_poll(void)
{
    if (!foreground || foreground == owner || pid_vnr(foreground) == 1)
        return;
    while (used < ARRAY_SIZE(pending)) {
        int ch = k3_ioread_word(K3_BOOT_UART_DATA);
        if (ch < 0)
            return;
        if (ch == 3 || ch == 26) {
            kill_pgrp(foreground, ch == 3 ? SIGINT : SIGSTOP, 1);
            return;
        }
        pending[(head + used) % ARRAY_SIZE(pending)] = ch;
        used++;
    }
}

static ssize_t k3_console_read(struct file *file, char __user *buf,
                               size_t count, loff_t *pos)
{
    size_t done = 0;

    /* The UART has no receive IRQ. Poll with IRQs enabled and yield on
     * demand. A full timer tick can take millions of guest instructions.
     * Read the native data register directly so -1 stays distinct from
     * every octet, including NUL and 255. */
    while (done < count) {
        int ch;

        if (foreground && task_pgrp(current) != foreground) {
            int ret = kill_pgrp(task_pgrp(current), SIGSTOP, 1);
            return done ? (ssize_t)done : (ret ? ret : -ERESTARTSYS);
        }
        local_irq_disable();
        if (foreground && !console_controller())
            k3_console_poll();
        if (used) {
            ch = pending[head];
            head = (head + 1) % ARRAY_SIZE(pending);
            used--;
        } else if (foreground && !console_controller()) {
            ch = -1;
        } else {
            ch = k3_ioread_word(K3_BOOT_UART_DATA);
        }
        local_irq_enable();
        if (foreground && !console_controller() && ch == 4)
            break;

        if (ch < 0) {
            if (done)
                break;
            if (k3_abi_has(file->f_flags, O_NONBLOCK))
                return -EAGAIN;
            if (signal_pending(current))
                return -ERESTARTSYS;
            cond_resched();
            continue;
        }
        if (put_user(ch, buf + done))
            return done ? (ssize_t)done : -EFAULT;
        ++done;
        /* The delegated shell can drain a burst of keys in one read.
         * End at the first submit, interrupt or EOF so subsequent input
         * stays in the UART queue for the next foreground consumer. */
        if (owner && task_tgid(current) == owner &&
            (ch == '\r' || ch == '\n' || ch == 3 || ch == 4))
            break;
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
    .unlocked_ioctl = k3_console_ioctl,
    .read = k3_console_read,
    .write = k3_console_write,
};

static int __init k3_console_init(void)
{
    return __register_chrdev(TTYAUX_MAJOR, 1, 1, "k3-uart", &k3_console_ops);
}
device_initcall(k3_console_init);
#endif
