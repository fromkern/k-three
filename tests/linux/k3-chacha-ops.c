// SPDX-License-Identifier: GPL-2.0-only
#include <linux/kernel.h>
#include <crypto/chacha.h>
#include <uapi/linux/random.h>

_Static_assert(_IOC_DIR(RNDGETENTCNT) == 2 && _IOC_TYPE(RNDGETENTCNT) == 'R' &&
               _IOC_SIZE(RNDGETENTCNT) == sizeof(int), "get entropy count");
_Static_assert(_IOC_DIR(RNDADDENTROPY) == 1 && _IOC_NR(RNDADDENTROPY) == 3 &&
               _IOC_SIZE(RNDADDENTROPY) == 2 * sizeof(int), "add entropy");
_Static_assert(_IOWR('R', 5, int) == 3221312005UL, "bidirectional command");
_Static_assert(GRND_NONBLOCK == 1 && GRND_RANDOM == 2 && GRND_INSECURE == 4, "getrandom flags");

int main(void)
{
    /* RFC 8439 section 2.3.2, XChaCha draft HChaCha20 vector and
     * upstream chacha_permute(12) with an all-zero key at counter max. */
    static const unsigned char expected20[] = {
        16, 241, 231, 228, 209, 59, 89, 21,
        80, 15, 221, 31, 163, 32, 113, 196,
        199, 209, 244, 199, 51, 192, 104, 3,
        4, 34, 170, 154, 195, 212, 108, 78,
        210, 130, 100, 70, 7, 159, 170, 9,
        20, 194, 215, 5, 217, 139, 2, 162,
        181, 18, 156, 209, 222, 22, 78, 185,
        203, 208, 131, 232, 162, 80, 60, 78,
    };
    static const unsigned char expected_h[] = {
        130, 65, 59, 66, 39, 178, 123, 254,
        211, 14, 66, 80, 138, 135, 125, 115,
        160, 249, 228, 213, 138, 116, 168, 83,
        193, 46, 196, 19, 38, 211, 236, 220,
    };
    static const unsigned char expected12[] = {
        215, 166, 175, 80, 241, 201, 42, 41,
        72, 66, 82, 187, 252, 226, 6, 241,
        125, 1, 221, 19, 149, 48, 163, 131,
        10, 181, 131, 193, 246, 46, 3, 18,
        130, 147, 97, 161, 154, 138, 149, 108,
        237, 234, 56, 4, 48, 255, 147, 44,
        208, 82, 219, 94, 148, 119, 131, 80,
        88, 184, 10, 39, 36, 6, 252, 116,
    };
    static struct chacha_state s;
    static u32 key[8];
    static u32 h[8];
    static u8 iv[16];
    static u8 out[64];
    for (int i = 0; i < 32; ++i)
        key[i / 4].octets[i % 4] = i;
    iv[0].octets[0] = 1;
    iv[7].octets[0] = 9;
    iv[11].octets[0] = 74;
    chacha_init(&s, key, iv);
    chacha20_block(&s, out);
    if (k3_chacha_lane(&s.x[12]) != 2) return -1;
    for (int i = 0; i < 64; ++i)
        if (out[i].octets[0] != expected20[i]) return -2;

    memset(iv, 0, sizeof(iv));
    iv[3].octets[0] = 9;
    iv[7].octets[0] = 74;
    iv[12].octets[0] = 49;
    iv[13].octets[0] = 65;
    iv[14].octets[0] = 89;
    iv[15].octets[0] = 39;
    chacha_init(&s, key, iv);
    hchacha_block_generic(&s, h, 20);
    for (int i = 0; i < 32; ++i)
        if (h[i / 4].octets[i % 4] != expected_h[i]) return -3;

    memset(iv, 0, sizeof(iv));
    memset(key, 0, sizeof(key));
    for (int i = 0; i < 4; ++i) iv[i].octets[0] = 255;
    chacha_init(&s, key, iv);
    chacha_block_generic(&s, out, 12);
    for (int i = 0; i < 64; ++i)
        if (out[i].octets[0] != expected12[i]) return -4;
    if (k3_chacha_lane(&s.x[12]) || k3_chacha_lane(&s.x[13])) return -5;
    chacha_zeroize_state(&s);
    for (int i = 0; i < 16; ++i)
        if (k3_chacha_lane(&s.x[i])) return -6;
    return 42;
}
