// SPDX-License-Identifier: GPL-2.0-only
#include <linux/base64.h>
#include <linux/earlycpio.h>
#include <linux/string.h>
#include <linux/io.h>
#include <linux/interrupt.h>
#include <asm/irq.h>

/* One uncompressed newc entry with a mixed-case hex field, a four-byte
 * aligned payload and a final pad octet. Test offsets from the archive
 * start independently of its guest address. */
static char archive[122];
static const char header[] =
    "070701" "000000aB" "000081A4" "00000000" "00000000" "00000001"
    "00000000" "00000003" "00000000" "00000000" "00000000" "00000000"
    "00000004" "00000000";

static int check_bulk_io(void)
{
    int source[] = { -3812798742493L, -1, 0, 256, 3812798742493L };
    int cells[7];
    int readback[5];
    unsigned char bytes[] = { 1, 2, 3, 4, 255, 255, 255, 255 };
    unsigned char result[8];

    memset_io(cells, -9, 7);
    memcpy_toio(cells + 1, source, 5);
    memcpy_fromio(readback, cells + 1, 5);
    for (int i = 0; i < 5; i++)
        if (readback[i] != source[i])
            return 9;
    if (cells[0] != -9 || cells[6] != -9)
        return 10;
    __iowrite32_copy(cells, bytes, 2);
    if (cells[0] != 67305985 || cells[1] != 4294967295UL || cells[2] != -1)
        return 11;
    __ioread32_copy(result, cells, 2);
    if (memcmp(result, bytes, 8))
        return 12;
    __iowrite64_copy(cells + 3, bytes, 1);
    if (cells[3] != cells[0] || cells[4] != cells[1] || cells[5] != source[4])
        return 13;
    memset_io(NULL, 3, 0);
    memcpy_toio(NULL, NULL, 0);
    memcpy_fromio(NULL, NULL, 0);
    __ioread32_copy(NULL, NULL, 0);
    __iowrite64_copy(NULL, NULL, 0);
    return 0;
}

int __clzsi2(int value);
int __ctzsi2(int value);
int __clzdi2(__k3_u54 value);
int __ctzdi2(__k3_u54 value);

static int check_counts(void)
{
    int cells[] = { -1, 0, 2, -2, 3812798742493L, -3812798742493L };
    __k3_u54 wide = { 0, 0 };
    if (__clzsi2(0) != 27 || __clzdi2(wide) != 54 || memweight(NULL, 0))
        return 14;
    if (memweight(cells, 6) != 59 || memweight(cells, 1) != 1)
        return 15;
    for (int i = 0; i < 27; i++) {
        unsigned int digit = 2U << i;
        if (__clzsi2((int)digit) != 26-i || __ctzsi2((int)digit) != i)
            return 16;
        wide.high = 0;
        wide.low = digit;
        if (__clzdi2(wide) != 53-i || __ctzdi2(wide) != i)
            return 17;
        wide.low = 0;
        wide.high = digit;
        if (__clzdi2(wide) != 26-i || __ctzdi2(wide) != 27+i)
            return 18;
    }
    wide.high = -1U;
    wide.low = 27;
    if (__clzdi2(wide) || __ctzdi2(wide) != 3)
        return 19;
    return 0;
}

int main(void);
int main(void)
{
    /* Both requests lack the required shared dev_id. Only the disconnected
     * sentinel may take the earlier -ENOTCONN path. Neither registers an IRQ. */
    if (IRQ_NOTCONNECTED != 2147483648U ||
        request_threaded_irq(IRQ_NOTCONNECTED, NULL, NULL, IRQF_SHARED,
                             "unconnected", NULL) != -ENOTCONN ||
        request_threaded_irq(K3_IRQ_TIMER, NULL, NULL, IRQF_SHARED,
                             "timer", NULL) != -EINVAL)
        return 46;
    char encoded[12];
    u8 input[5] = { { { 255 } }, { { 238 } }, { { 0 } }, { { 1 } }, { { 2 } } };
    u8 output[6];
    const char *expected[] = { "", "/w==", "/+4=", "/+4A", "/+4AAQ==", "/+4AAQI=" };
    for (int n = 0; n <= 5; ++n) {
        int len = base64_encode(input, n, encoded);
        if (len != strlen(expected[n]) || memcmp(expected[n], encoded, len))
            return 1;
        output[n].octets[0] = 99;
        if (base64_decode(encoded, len, output) != n || output[n].octets[0] != 99)
            return 2;
        for (int i = 0; i < n; ++i)
            if (input[i].octets[0] != output[i].octets[0])
                return 3;
    }
    input[0].octets[0] = 256;
    if (base64_encode(input, 1, encoded) != -1 ||
        base64_decode("Q!", 2, output) != -1 ||
        base64_decode("QQ\0=", 4, output) != -1 ||
        base64_decode("QR", 2, output) != -1)
        return 4;
    for (int shift = 0; shift < 3; ++shift) {
        char *p = archive + shift;
        long next = -1;
        struct cpio_data file;
        memcpy(p, header, 110);
        memcpy(p + 110, "d/f", 4);
        memcpy(p + 116, "abc", 4);
        file = find_cpio_data("d/", p, 120, &next);
        if (file.data != p + 116 || file.size != 3 || next != 120 ||
            file.name[0] != 'f' || file.name[1])
            return 5;
        file = find_cpio_data("d/", p, 119, NULL);
        if (file.data)
            return 6;
        p[113] = 'x';
        file = find_cpio_data("d/", p, 120, NULL);
        if (file.data)
            return 7;
        p[113] = 0;
        p[9] = 'X';
        file = find_cpio_data("d/", p, 120, NULL);
        if (file.data)
            return 8;
    }
    int error = check_bulk_io();
    if (error)
        return error;
    error = check_counts();
    return error ? error : 42;
}
