// SPDX-License-Identifier: EUPL-1.2
/* A T27R archive contains full native words, including program text.
 * The ramfs inode and page cache own all data before free_initmem(). */
#include <linux/init.h>
#include <linux/fs.h>
#include <linux/file.h>
#include <linux/init_syscalls.h>

extern const long k3_archive[], k3_archive_end[];

static int __init k3_unpack_file(const char *name, umode_t mode,
                                 const long *data, size_t size)
{
    struct file *file;
    loff_t pos = { 0 };
    int error = 0;

    if (S_ISDIR(mode))
        return size ? -EINVAL : init_mkdir(name, mode % 4096);
    if (!S_ISREG(mode))
        return -EINVAL;
    file = filp_open(name, O_CREAT + O_WRONLY + O_EXCL, mode % 4096);
    if (IS_ERR(file))
        return PTR_ERR(file);
    while (size) {
        ssize_t n = kernel_write(file, data, size, &pos);
        if (n <= 0) {
            error = n ? n : -EIO;
            break;
        }
        data += n;
        size -= n;
    }
    /* Close the writer before Linux acquires deny_write_access on /init. */
    __fput_sync(file);
    return error;
}

static int __init k3_unpack(void)
{
    const long *p = k3_archive;
    const long *end = k3_archive_end;
    unsigned int files = 0;

    if (end - p < 5 || p[0] != 'T' || p[1] != '2' || p[2] != '7' ||
        p[3] != 'R' || p[4] != 1)
        return -EINVAL;
    p += 5;
    while (p < end) {
        unsigned long length, size, mode;
        const char *name;
        int err;

        if (end - p < 3)
            return -EINVAL;
        length = p[0];
        mode = p[1];
        size = p[2];
        p += 3;
        if (length < 3 || length > 256 || length > end - p ||
            mode >= 65536 || size > end - p - length ||
            p[0] != '/' || p[length - 1])
            return -EINVAL;
        name = (const char *)p;
        if (strnlen(name, length) != length - 1)
            return -EINVAL;
        p += length;
        err = k3_unpack_file(name, mode, p, size);
        if (err) {
            pr_err("K3 initramfs: %s failed (%d)\n", name, err);
            return err;
        }
        p += size;
        files++;
    }
    pr_info("K3 initramfs: unpacked %u entries (%lu cells)\n",
            files, (unsigned long)(end - k3_archive));
    return 0;
}
rootfs_initcall(k3_unpack);
