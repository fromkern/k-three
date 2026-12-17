/* SPDX-License-Identifier: EUPL-1.2 */
#include <asm/uaccess.h>
#include <asm/k3_nofault.h>

int k3_nofault(void);
int k3_nofault(void)
{
    int src[2] = { -3812798742493, 3812798742493 };
    int dst[2] = { 0, 0 };
    int *user = (int *)59777;
    int pa;
    if (k3_nofault_copy(dst, src, 2, 0, 0) || dst[0] != src[0] || dst[1] != src[1])
        return -1;
    if (k3_nofault_copy(dst, (void *)531441, 1, 0, 0) != -14 ||
        k3_nofault_copy((void *)531441, src, 1, 0, 0) != -14 ||
        k3_nofault_copy(dst, (void *)-1, 2, 0, 0) != -14)
        return -2;
    if (k3t_write(1, 1) || !k3t_command(4) ||
        !k3t_map(1, 59049, 4782969, 11) || !k3t_map(1, 59778, 4783698, 11))
        return -3;
    if (k3_nofault_copy(user, src, 1, 0, 1) != -14) return -4;
    k3_uaccess_set_asid(1);
    dst[0] = 0;
    dst[1] = 0;
    if (k3_nofault_copy(user, src, 2, 0, 1) || k3_nofault_copy(dst, user, 2, 1, 0) ||
        dst[0] != src[0] || dst[1] != src[1])
        return -5;
    if (k3t_translate(0, K3_NATIVE_UACCESS_WINDOW, 1, &pa)) return -6;
    if (k3t_write(1, 1) || k3t_write(2, 59778) || k3t_write(4, 9) || !k3t_command(3)) return -7;
    if (k3_nofault_copy(user + 1, src, 1, 0, 1) != -14 ||
        k3_nofault_copy(dst, user + 1, 1, 1, 0) || dst[0] != src[1])
        return -8;
    /* A mapped writable page with no backing frame passes translation.
     * Freeze the allocation budget at current use for this image only. */
    if (!k3t_map(0, 4784427, 4784427, 3) || !k3t_translate(0, 4784427, 2, &pa) ||
        k3t_write(20, k3t_read(23)) || !k3t_command(8))
        return -9;
    if (k3_nofault_copy((void *)4784427, src, 1, 0, 0) != -14) return -10;
    if (k3t_read(10) != 0 || k3t_read(31) || *(volatile int *)4784427 != 0) return -11;
    if (k3_nofault_copy(dst, src, 1, 0, 0) || dst[0] != src[0]) return -12;
    return 42;
}
