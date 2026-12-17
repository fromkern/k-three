/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/sched.h>
#include <linux/prctl.h>
#include <linux/uaccess.h>
#include <asm/k3_prlimit.h>
#include <k3/control.h>

int k3_sys_ops(void);
int k3_sys_ops(void)
{
    struct prctl_mm_map map = { .start_code = ULONG_MAX };
    struct sysinfo info = { .totalram = 10, .totalswap = 3, .freehigh = 2, .mem_unit = PAGE_SIZE };
    __u64 encoded = RLIM64_INFINITY;
    unsigned long result;
    if (map.start_code != ULONG_MAX || !k3_rlimit_decode(&encoded, &result) ||
        result != RLIM_INFINITY)
        return 1;
    k3_rlimit_encode(RLIM_INFINITY - 1, &encoded);
    if (!k3_rlimit_decode(&encoded, &result) || result != RLIM_INFINITY - 1)
        return 2;
    encoded.octets[7] = 256;
    if (k3_rlimit_decode(&encoded, &result) || result != RLIM_INFINITY - 1)
        return 3;
    k3_rlimit_encode(RLIM_INFINITY, &encoded);
    for (int i = 0; i < 8; i++)
        if (encoded.octets[i] != 255)
            return 4;
    k3_sysinfo_scale(&info);
    if (info.mem_unit != 1 || info.totalram != 7290 || info.totalswap != 2187 ||
        info.freehigh != 1458)
        return 5;
    info.mem_unit = PAGE_SIZE;
    info.totalram = ULONG_MAX / PAGE_SIZE;
    k3_sysinfo_scale(&info);
    if (info.mem_unit != PAGE_SIZE || info.totalram != ULONG_MAX / PAGE_SIZE ||
        info.totalswap != 2187)
        return 6;
    struct __kernel_old_timeval tv = k3_usage_time((__k3_u54){ 0, 1 });
    if (tv.tv_sec != 7625 || tv.tv_usec != 597484)
        return 7;

    /* A terminator at the last mapped cell must avoid the next page. */
    char *page = (char *)65610;
    char *user = page + PAGE_SIZE - 3;
    char input[3] = { 'a', 'b', 0 };
    char dst[4] = { 7, 7, 7, 7 };
    if (strnlen_user(user, 3) || strnlen_user(user, -1))
        return 14;
    if (strncpy_from_user(dst, user, 0) || strncpy_from_user(dst, user, 3) != -EFAULT)
        return 8;
    if (k3t_write(1, 1) != 0 || !k3t_command(4) ||
        !k3t_map(1, (int)page, 4790259, 11))
        return 9;
    k3_uaccess_set_asid(1);
    if (raw_copy_to_user(user, input, 3) ||
        strnlen_user(user, 0) || strnlen_user(user, 1) != 2 ||
        strnlen_user(user, 3) != 3 || strnlen_user(user, 4) != 3 ||
        strncpy_from_user(dst, user, 1) != 1 || dst[0] != 'a' || dst[1] != 7 ||
        strncpy_from_user(dst, user, 4) != 2 || dst[1] != 'b' || dst[2] || dst[3] != 7)
        return 10;
    if (raw_copy_to_user(user + 2, input, 1) ||
        strnlen_user(user, 3) != 4 || strnlen_user(user, 4) ||
        strncpy_from_user(dst, user, 4) != -EFAULT || dst[2] != 'a' || dst[3] != 7)
        return 11;
    k3_uaccess_set_asid(0);
    if (!k3t_unmap(1, (int)page))
        return 12;
    /* Unmapping leaves the address space allocated. Drop it as well. */
    if (k3t_write(1, 1) || !k3t_command(6))
        return 13;
    return 0;
}
