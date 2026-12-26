// SPDX-License-Identifier: GPL-2.0-only
#include <linux/kernel.h>
#include <asm/k3_irq_pool.h>
#include <asm/k3_pointer_hash.h>

/* OpenSSL SipHash-2-4, eight input octets in little-endian order,
 * key 00..0f, low 32 output bits. Include both sides of the sign boundary. */
static int check_pointer_ids(void)
{
    u8 key[16];
    for (int i = 0; i < 16; i++)
        key[i].octets[0] = i;
    if (k3_pointer_id(NULL, key) != 2692120999UL) return 21;
    if (k3_pointer_id((void *)1UL, key) != 2246496758UL) return 22;
    if (k3_pointer_id((void *)4294967296UL, key) != 2522200523UL) return 23;
    if (k3_pointer_id((void *)4294967297UL, key) != 2679966278UL) return 24;
    if (k3_pointer_id((void *)3812798742493UL, key) != 1954128074UL) return 25;
    if (k3_pointer_id((void *)3812798742494UL, key) != 2218324012UL) return 26;
    if (k3_pointer_id((void *)7625597484986UL, key) != 3851040000UL) return 27;
    return 0;
}

/* Expected lanes from Linux SIPHASH_PERMUTATION after each input pair.
 * Input two is IP XOR swab64(257). No kernel entropy is credited here. */
static int check_irq_pool(void)
{
    struct k3_sip_lane s[4] = K3_IRQ_POOL_INIT;
    k3_irq_mix(s, 7625597484986UL, 3812798743493UL, 257);
    if (s[0].lo != 3144601969L || s[0].hi != 1912607941L) return 1;
    if (s[1].lo != 3242751759L || s[1].hi != 1856848693L) return 2;
    if (s[2].lo != 238605584L || s[2].hi != 3288829772L) return 3;
    if (s[3].lo != 2479666635L || s[3].hi != 1003756601L) return 4;
    k3_irq_mix(s, 0, 4294967296UL, 0);
    if (s[0].lo != 1325562333L || s[0].hi != 1585191808L) return 5;
    if (s[1].lo != 365778993L || s[1].hi != 1085821500L) return 6;
    if (s[2].lo != 377181360L || s[2].hi != 2775476470L) return 7;
    if (s[3].lo != 1824692467L || s[3].hi != 1201076014L) return 8;
    if (k3_irq_credit(0) != 1 || k3_irq_credit(128) != 2 ||
        k3_irq_credit(65535) != 128 || k3_irq_credit(65536) != 1) return 9;
    if (k3_delta_credit(1) || k3_delta_credit(2) != 1 ||
        k3_delta_credit(2047) != 10 || k3_delta_credit(4096) != 11) return 10;
    return 0;
}

static int check_cells(void)
{
    /* hashlib.blake2s over concatenated six-octet little-endian residues. */
    static const unsigned long src[] = { 0UL, 1UL, 255UL, 256UL, 19683UL, 4294967296UL, 7625597484986UL, 3812798742493UL };
    static const unsigned char digest[] = {
        215, 15, 170, 189, 61, 36, 252, 102,
        183, 169, 239, 215, 84, 34, 250, 117,
        189, 184, 19, 222, 38, 111, 76, 90,
        9, 107, 43, 252, 228, 195, 142, 94,
    };
    static struct blake2s_state hash;
    static u8 out[32];
    blake2s_init(&hash, 32);
    k3_blake2s_cells(&hash, src, 3);
    k3_blake2s_cells(&hash, src + 3, 5);
    blake2s_final(&hash, out);
    for (int i = 0; i < 32; i++)
        if (out[i].octets[0] != digest[i]) return 11;
    static const unsigned char keyed[] = {
        57, 40, 65, 48, 137, 10, 72, 152,
        104, 63, 158, 26, 87, 173, 158, 234,
        231,
    };
    static u8 seed[32];
    for (int i = 0; i < 32; i++) seed[i].octets[0] = i;
    k3_extract_cells(out, 17, seed, src, 8);
    for (int i = 0; i < 17; i++)
        if (out[i].octets[0] != keyed[i]) return 18;
    return 0;
}

static int check_input(void)
{
    unsigned int tag = 0;
    unsigned char last = 0;
    if (!k3_input_event_tag(1, 30, -1, &tag, &last) ||
        tag != 4294967280UL || last != 255) return 12;
    if (k3_input_event_tag(65536, 0, 0, &tag, &last) ||
        k3_input_event_tag(0, 65536, 0, &tag, &last) ||
        k3_input_event_tag(0, 0, 4294967296UL, &tag, &last) ||
        tag != 4294967280UL || last != 255) return 13;
    if (!k3_input_event_tag(65535, 65535, -2147483648L, &tag, &last) ||
        tag != 2148470768UL || last) return 14;
    for (int i = 0; i < 9; ++i) {
        bool nonblock = false, insecure = false;
        if (k3_getrandom_options(i, &nonblock, &insecure) != (i < 6))
            return 15;
        if (i < 6 && (nonblock != i % 2 || insecure != (i >= 4))) return 16;
        if (i >= 6 && (nonblock || insecure)) return 17;
    }
    return 0;
}

int main(void)
{
    int check = check_input();
    if (check) return -check;
    int ret = check_irq_pool();
    if (!ret) ret = check_cells();
    if (!ret) ret = check_pointer_ids();
    return ret ? -ret : 42;
}
