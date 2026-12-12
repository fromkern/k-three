/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/types.h>
#include <linux/kdev_t.h>

enum { console_dev = MKDEV(5, 1) };
int k3_dev_ops(void);
int k3_dev_ops(void)
{
    if (sizeof(dev_t) != 1 || new_encode_dev(console_dev) != 1281U) return 1;
    if (MKDEV(5, MINORMASK) + 1 != MKDEV(6, 0)) return 2;
    if (old_valid_dev(MKDEV(256, 0)) || old_valid_dev(MKDEV(0, 256))) return 3;
    u16 old = old_encode_dev(MKDEV(255, 7));
    if (old.octets[0] != 7 || old.octets[1] != 255 ||
        old_decode_dev(old) != MKDEV(255, 7)) return 4;
    dev_t dev = MKDEV(0xabc, 0xdef12);
    if (new_encode_dev(dev) != 0xdefabc12U || new_decode_dev(0xdefabc12U) != dev) return 5;
    if (new_decode_dev(4294967295U) != MKDEV(4095, MINORMASK)) return 6;
    u32 field = k3_new_dev_field(dev);
    if (field.octets[0] != 0x12 || field.octets[1] != 0xbc ||
        field.octets[2] != 0xfa || field.octets[3] != 0xde) return 7;
    dev_t decoded = 0;
    if (!k3_read_dev_field(&field, &decoded) || decoded != dev) return 8;
    field.octets[3] = 256;
    if (k3_read_dev_field(&field, &decoded) || decoded != dev) return 9;
    u64 huge = huge_encode_dev(dev);
    if (huge.octets[4] || huge.octets[5] || huge.octets[6] || huge.octets[7]) return 10;
    huge.octets[7] = 255;
    if (huge_decode_dev(huge) != dev) return 11;
    if (sysv_valid_dev(MKDEV(16384, 0)) || sysv_valid_dev(MKDEV(0, 262144))) return 12;
    field = sysv_encode_dev(MKDEV(16383, 262143));
    if (sysv_major(field) != 16383 || sysv_minor(field) != 262143) return 13;
    if (field.octets[0] != 255 || field.octets[1] != 255 ||
        field.octets[2] != 255 || field.octets[3] != 255) return 14;
    return 0;
}
