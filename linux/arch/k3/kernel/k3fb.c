// SPDX-License-Identifier: EUPL-1.2
/* Native T27 pixel device for the UP console profile. No user MMIO mapping. */
#include <linux/init.h>
#include <linux/fs.h>
#include <linux/major.h>
#include <linux/init_syscalls.h>
#include <linux/uaccess.h>
#include <asm/io.h>
#include <uapi/asm/k3_fb.h>

#define FB_REG(n) ((volatile void *)(6130UL + (n)))
static int fb_width, fb_height;
#define COLORS 27
#define PIXELS (fb_width * fb_height)

static ssize_t k3fb_transfer(char __user *buffer, size_t count, loff_t *pos, int write)
{
    size_t done = 0;
    int cells[81];

    if (!pos || pos->high || pos->low < 0 || pos->low > PIXELS)
        return -EINVAL;
    if (write && count && pos->low == PIXELS)
        return -ENOSPC;
    if (count > PIXELS - pos->low)
        count = PIXELS - pos->low;
    while (done < count) {
        unsigned long flags;
        int i, n = min_t(size_t, count - done, ARRAY_SIZE(cells));
        if (write) {
            if (copy_from_user(cells, buffer + done, n))
                return done ? (ssize_t)done : -EFAULT;
            for (i = 0; i < n; i++)
                if (cells[i] < 0 || cells[i] >= COLORS)
                    return done ? (ssize_t)done : -EINVAL;
        }
        /* Do not hold the controller cursor across a user access. */
        local_irq_save(flags);
        k3_iowrite_word(pos->low, FB_REG(3));
        for (i = 0; i < n; i++) {
            if (write)
                k3_iowrite_word(cells[i], FB_REG(4));
            else
                cells[i] = k3_ioread_word(FB_REG(4));
        }
        local_irq_restore(flags);
        if (!write && copy_to_user(buffer + done, cells, n))
            return done ? (ssize_t)done : -EFAULT;
        pos->low += n;
        done += n;
    }
    return done;
}

static ssize_t k3fb_read(struct file *f, char __user *p, size_t n, loff_t *pos)
{
    return k3fb_transfer(p, n, pos, 0);
}

static ssize_t k3fb_write(struct file *f, const char __user *p, size_t n, loff_t *pos)
{
    return k3fb_transfer((char __user *)p, n, pos, 1);
}

static long k3fb_rects(void __user *arg)
{
    struct k3fb_batch batch;
    int i;
    unsigned long flags;

    struct k3fb_batch __user *source = arg;
    if (get_user(batch.count, &source->count))
        return -EFAULT;
    if (batch.count < 1 || batch.count > K3FB_MAX_RECTS)
        return -EINVAL;
    if (copy_from_user(batch.rects, source->rects, batch.count * sizeof(batch.rects[0])))
        return -EFAULT;
    for (i = 0; i < batch.count; i++) {
        struct k3fb_rect *r = &batch.rects[i];
        if (r->x < 0 || r->x >= fb_width || r->y < 0 || r->y >= fb_height ||
            r->width <= 0 || r->width > fb_width - r->x ||
            r->height <= 0 || r->height > fb_height - r->y ||
            r->color < 0 || r->color >= COLORS)
            return -EINVAL;
    }
    local_irq_save(flags);
    for (i = 0; i < batch.count; i++) {
        struct k3fb_rect *r = &batch.rects[i];
        k3_iowrite_word(r->x, FB_REG(5));
        k3_iowrite_word(r->y, FB_REG(6));
        k3_iowrite_word(r->width, FB_REG(7));
        k3_iowrite_word(r->height, FB_REG(8));
        k3_iowrite_word(r->color, FB_REG(9));
    }
    local_irq_restore(flags);
    return 0;
}

/* The mask is supplied entirely by userspace. Each column is seven
 * base-three digits, top first. Nonzero digits select the foreground.
 * Reuse the rectangle engine without allocating another pixel surface. */
static long k3fb_stamps(void __user *arg)
{
    struct k3fb_stamps __user *src = arg;
    struct k3fb_stamp items[K3FB_MAX_RECTS];
    int count, i, col;
    if (get_user(count, &src->count))
        return -EFAULT;
    if (count < 1 || count > K3FB_MAX_RECTS)
        return -EINVAL;
    if (copy_from_user(items, src->items, count * sizeof(items[0])))
        return -EFAULT;
    for (i = 0; i < count; i++) {
        const struct k3fb_stamp *p = &items[i];
        if (p->x < 0 || p->x > fb_width - 5 || p->y < 0 || p->y > fb_height - 7 ||
            p->color < 0 || p->color >= COLORS ||
            p->first < 0 || p->first >= 10460353203L ||
            p->last < 0 || p->last >= 4782969)
            return -EINVAL;
    }
    for (i = 0; i < count; i++) {
        const struct k3fb_stamp *p = &items[i];
        long digits = p->first;
        unsigned long flags;
        local_irq_save(flags);
        k3_iowrite_word(1, FB_REG(7));
        for (col = 0; col < 5; col++) {
            int row = 0, mask;
            if (col == 3)
                digits = p->last;
            mask = digits % 2187;
            digits /= 2187;
            k3_iowrite_word(p->x + col, FB_REG(5));
            while (mask) {
                int start;
                while (mask % 3 == 0) {
                    row++;
                    mask /= 3;
                }
                start = row;
                while (mask % 3) {
                    row++;
                    mask /= 3;
                }
                k3_iowrite_word(p->y + start, FB_REG(6));
                k3_iowrite_word(row - start, FB_REG(8));
                k3_iowrite_word(p->color, FB_REG(9));
            }
        }
        local_irq_restore(flags);
    }
    return 0;
}

static long k3fb_ioctl(struct file *f, unsigned int cmd, unsigned long arg)
{
    struct k3fb_info info;
    if (cmd == K3FB_INFO) {
        info.width = k3_ioread_word(FB_REG(0));
        info.height = k3_ioread_word(FB_REG(1));
        info.colors = k3_ioread_word(FB_REG(2));
        info.attached = k3_ioread_word(FB_REG(10));
        return copy_to_user((void __user *)arg, &info, sizeof(info)) ? -EFAULT : 0;
    }
    if (cmd != K3FB_RECTS && cmd != K3FB_STAMPS && cmd != K3FB_PRESENT)
        return -ENOIOCTLCMD;
    if (!k3_fmode_has(&f->f_mode, FMODE_WRITE))
        return -EBADF;
    if (cmd == K3FB_STAMPS)
        return k3fb_stamps((void __user *)arg);
    if (cmd == K3FB_RECTS)
        return k3fb_rects((void __user *)arg);
    if (!k3_ioread_word(FB_REG(10)))
        return -ENODEV;
    k3_iowrite_word(1, FB_REG(10));
    return k3_ioread_word(FB_REG(10)) == 1 ? 0 : -EIO;
}

static const struct file_operations k3fb_ops = {
    .open = nonseekable_open,
    .read = k3fb_read,
    .write = k3fb_write,
    .unlocked_ioctl = k3fb_ioctl,
};

static int __init k3fb_init(void)
{
    int ret;
    fb_width = k3_ioread_word(FB_REG(0));
    fb_height = k3_ioread_word(FB_REG(1));
    if (!((fb_width == 324 && fb_height == 216) ||
          (fb_width == 486 && fb_height == 324)) ||
        k3_ioread_word(FB_REG(2)) != COLORS)
        return -ENODEV;
    ret = __register_chrdev(FB_MAJOR, 0, 1, "k3fb", &k3fb_ops);
    if (ret < 0)
        return ret;
    ret = init_mknod("/dev/fb0", S_IFCHR + S_IRUSR + S_IWUSR,
                     new_encode_dev(MKDEV(FB_MAJOR, 0)));
    if (ret)
        __unregister_chrdev(FB_MAJOR, 0, 1, "k3fb");
    return ret;
}
device_initcall(k3fb_init);
