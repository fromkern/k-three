// SPDX-License-Identifier: GPL-2.0
#include <linux/fs.h>
#include <linux/xattr.h>
#include <asm/k3_libfs.h>
#include <asm/k3_open.h>

/* upstream xattr decoder */

int main(void)
{
    struct xattr_args args = { 0 };
    unsigned char upper[8] = { 186, 127, 7, 121, 239, 6, 0, 0 };
    void *ptr = NULL;
    size_t size = 0;
    unsigned int flags = 0;

    if (sizeof(args) != 16)
        return 1;
    for (int i = 0; i < 8; ++i)
        args.value.octets[i] = upper[i];
    for (int i = 0; i < 4; ++i)
        args.size.octets[i] = 255;
    args.flags.octets[0] = XATTR_REPLACE;
    if (k3_xattr_decode(&args, &ptr, &size, &flags) || (unsigned long)ptr != ULONG_MAX ||
        size != 4294967295UL || !k3_abi_has(flags, XATTR_REPLACE) ||
        k3_abi_has(flags, XATTR_CREATE))
        return 2;
    args.value.octets[0]++;
    if (k3_xattr_decode(&args, &ptr, &size, &flags) != -EFAULT)
        return 3;
    args.value.octets[0]--;
    args.flags.octets[3] = 256;
    if (k3_xattr_decode(&args, &ptr, &size, &flags) != -EINVAL)
        return 4;
    args.flags.octets[3] = 0;
    args.size.octets[0] = 256;
    if (k3_xattr_decode(&args, &ptr, &size, &flags) != -EINVAL)
        return 5;
    args.size.octets[0] = 0;
    args.value.octets[7] = 256;
    if (k3_xattr_decode(&args, &ptr, &size, &flags) != -EINVAL ||
        (unsigned long)ptr != ULONG_MAX || size != 4294967295UL || flags != XATTR_REPLACE)
        return 6;
    return 42;
}
