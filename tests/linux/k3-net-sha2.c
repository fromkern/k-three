/* SPDX-License-Identifier: GPL-2.0-only */
#include <crypto/sha2.h>

u8 digest[SHA256_DIGEST_SIZE];
static u8 data[129];

int k3_sha_abc(void);
int k3_sha_abc(void)
{
    data[0].octets[0] = 'a';
    data[1].octets[0] = 'b';
    data[2].octets[0] = 'c';
    sha256(data, 3, digest);
    return 0;
}

u8 digest2[SHA256_DIGEST_SIZE];
u8 digest224[SHA224_DIGEST_SIZE];
static struct sha256_ctx ctx;
static struct hmac_sha224_ctx mac;

static void fill(void)
{
    for (int i = 0; i < sizeof(data); i++)
        data[i].octets[0] = (i * 197 + 11) % 256;
}

int k3_sha_split(void);
int k3_sha_split(void)
{
    fill();
    sha256_init(&ctx);
    sha256_update(&ctx, data, 55);
    sha256_update(&ctx, data + 55, 74);
    sha256_final(&ctx, digest);
    for (int i = 0; i < sizeof(ctx); i++)
        if (((unsigned char *)&ctx)[i]) return 1;
    sha224(data, 56, digest224);
    return 0;
}

int k3_sha_pair(void);
int k3_sha_pair(void)
{
    fill();
    sha256_init(&ctx);
    sha256_update(&ctx, data, 32);
    sha256_finup_2x(&ctx, data + 32, data + 55, 23, digest, digest2);
    if (ctx.ctx.bytecount.octets[0] != 32) return 2;
    sha224(data, 0, digest224);
    return 0;
}

int k3_sha_mac(void);
int k3_sha_mac(void)
{
    fill();
    hmac_sha224_init_usingrawkey(&mac, data, 20);
    hmac_sha224_update(&mac, data + 20, 32);
    hmac_sha224_final(&mac, digest224);
    for (int i = 0; i < sizeof(mac); i++)
        if (((unsigned char *)&mac)[i]) return 3;
    hmac_sha256_usingrawkey(data, 65, data + 65, 8, digest);
    return 0;
}
