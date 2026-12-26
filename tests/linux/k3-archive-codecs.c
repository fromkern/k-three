// SPDX-License-Identifier: GPL-2.0-only
#include <linux/base64.h>
#include <linux/earlycpio.h>
#include <linux/string.h>

/* One uncompressed newc entry with a mixed-case hex field, a four-byte
 * aligned payload and a final pad octet. Test offsets from the archive
 * start independently of its guest address. */
static char archive[122];
static const char header[] =
    "070701" "000000aB" "000081A4" "00000000" "00000000" "00000001"
    "00000000" "00000003" "00000000" "00000000" "00000000" "00000000"
    "00000004" "00000000";

int main(void);
int main(void)
{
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
    return 42;
}
