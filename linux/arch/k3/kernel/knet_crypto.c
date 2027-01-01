// SPDX-License-Identifier: EUPL-1.2
/* Serialize a whole primitive, including all partial user copies.
 * Reset the device even on a failed copy. Never let a guest submit
 * non-octets or a malformed length to a faulting MMIO register. */
#include <linux/errno.h>
#include <linux/mutex.h>
#include <linux/uaccess.h>
#include <asm/io.h>
#include "knet_crypto.h"

#define CAP ((volatile void *)6146UL)
#define DATA_REG ((volatile void *)6147UL)
#define CMD_REG ((volatile void *)6148UL)
static DEFINE_MUTEX(crypto_lock);

static int crypto_transfer(struct knet_crypto *c)
{
    int n, i, j, count;
    int buf[81];
    for (i = 0; i < c->count; i += count) {
        count = c->count - i;
        if (count > 81)
            count = 81;
        if (copy_from_user(buf, c->input + i, count))
            return -EFAULT;
        for (j = 0; j < count; j++) {
            if (buf[j] < 0 || buf[j] > 255)
                return -EINVAL;
            k3_iowrite_word(buf[j], DATA_REG);
        }
    }
    k3_iowrite_word(c->op, CMD_REG);
    n = k3_ioread_word(CMD_REG);
    if (n < 0)
        return -EBADMSG;
    if (n > c->capacity)
        return -EMSGSIZE;
    for (i = 0; i < n; i += count) {
        count = n - i;
        if (count > 81)
            count = 81;
        for (j = 0; j < count; j++)
            buf[j] = k3_ioread_word(DATA_REG);
        if (copy_to_user(c->output + i, buf, count))
            return -EFAULT;
    }
    return n;
}

int knet_crypto_call(unsigned long arg)
{
    struct knet_crypto c;
    int result;
    if (copy_from_user(&c, (void __user *)arg, sizeof(c)))
        return -EFAULT;
    if (c.op < K3C_RANDOM || c.op > K3C_SIGNATURE ||
        c.count < 0 || c.count > K3C_MAX || c.capacity < 0 || c.capacity > K3C_MAX)
        return -EINVAL;
    if (!k3_ioread_word(CAP))
        return -ENODEV;
    mutex_lock(&crypto_lock);
    k3_iowrite_word(0, CMD_REG);
    result = crypto_transfer(&c);
    k3_iowrite_word(0, CMD_REG);
    mutex_unlock(&crypto_lock);
    return result;
}

/* Preserve the disconnected/raw profile when no accelerator is present.
 * A failed attached RNG must never silently downgrade to deterministic data. */
int knet_random_flow(int *port, long *sequence)
{
    int i, ret = -EIO;
    if (!k3_ioread_word(CAP))
        return 0;
    mutex_lock(&crypto_lock);
    k3_iowrite_word(0, CMD_REG);
    k3_iowrite_word(K3C_RANDOM, CMD_REG);
    if (k3_ioread_word(CMD_REG) == 32) {
        int a = k3_ioread_word(DATA_REG);
        *port = 49152 + (a % 64) * 256 + k3_ioread_word(DATA_REG);
        *sequence = 0;
        for (i = 0; i < 4; i++)
            *sequence = *sequence * 256 + k3_ioread_word(DATA_REG);
        ret = 1;
    }
    k3_iowrite_word(0, CMD_REG);
    mutex_unlock(&crypto_lock);
    return ret;
}
