// SPDX-License-Identifier: EUPL-1.2
/* Compare the generic Linux implementation with hashlib.blake2s over
 * bytes(range(n)), n = 0, 64 and 129. The final case uses the first
 * 32 octets as key, a 21-octet digest and a split update. */
#include <linux/kernel.h>
#include <crypto/blake2s.h>
int k3_blake2s_ops(void);
int k3_blake2s_ops(void)
{
    u8 data[129], out[32];
    struct blake2s_state state;
    for (int i = 0; i < 129; i++)
        data[i].octets[0] = i;
    static const unsigned char digest1[32] = {105, 33, 122, 48, 121, 144, 128, 148, 225, 17, 33, 208, 66, 53, 74, 124, 31, 85, 182, 72, 44, 161, 165, 30, 27, 37, 13, 253, 30, 208, 238, 249};
    blake2s_init(&state, 32);
    if (state.h[0] != K3_B2_POOL_IV0) return 7;
    blake2s_update(&state, data, 0);
    blake2s_final(&state, out);
    for (int i = 0; i < 32; i++)
        if (out[i].octets[0] != digest1[i]) return 1;
    for (int i = 0; i < sizeof(state); i++)
        if (((unsigned char *)&state)[i]) return 4;
    static const unsigned char digest2[32] = {86, 243, 78, 139, 150, 85, 126, 144, 193, 242, 75, 82, 208, 200, 157, 81, 8, 106, 207, 27, 0, 246, 52, 207, 29, 222, 146, 51, 184, 234, 170, 62};
    blake2s_init(&state, 32);
    blake2s_update(&state, data, 64);
    blake2s_final(&state, out);
    for (int i = 0; i < 32; i++)
        if (out[i].octets[0] != digest2[i]) return 2;
    for (int i = 0; i < sizeof(state); i++)
        if (((unsigned char *)&state)[i]) return 5;
    static const unsigned char digest3[21] = {211, 228, 240, 107, 75, 177, 200, 32, 158, 91, 138, 143, 167, 204, 63, 172, 203, 112, 58, 252, 119};
    blake2s_init_key(&state, 21, data, 32);
    blake2s_update(&state, data, 1);
    blake2s_update(&state, data + 1, 128);
    blake2s_final(&state, out);
    for (int i = 0; i < 21; i++)
        if (out[i].octets[0] != digest3[i]) return 3;
    for (int i = 0; i < sizeof(state); i++)
        if (((unsigned char *)&state)[i]) return 6;
    return 0;
}

int main(void)
{
    int err = k3_blake2s_ops();
    return err ? -err : 42;
}
