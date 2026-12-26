// SPDX-License-Identifier: GPL-2.0
#include <linux/sched.h>
#include <linux/fs.h>
#include <asm/k3_open.h>

/* upstream utimensat validation */

int main(void)
{
    if (nsec_valid(-1) || !nsec_valid(0) || !nsec_valid(999999999) ||
        nsec_valid(1000000000) || nsec_valid(1073741821) ||
        !nsec_valid(1073741822) || !nsec_valid(1073741823) ||
        nsec_valid(1073741824) || UTIME_OMIT != 1073741822 || UTIME_NOW != 1073741823)
        return 1;
    for (int flags = 0; flags < 4; flags++) {
        int abi = (flags % 2 ? AT_SYMLINK_NOFOLLOW : 0) +
                  (flags / 2 ? AT_EMPTY_PATH : 0);

        if (!k3_at_valid(abi, false) || k3_at_valid(abi + AT_EACCESS, false) ||
            k3_abi_has(abi, AT_EMPTY_PATH) != flags / 2 ||
            k3_abi_has(abi, AT_SYMLINK_NOFOLLOW) != flags % 2)
            return 2;
    }
    return 42;
}
