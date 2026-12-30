/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/bitfield.h>
#include <linux/virtio_config.h>

/* Change only the highest generation octet during the first read. */
static struct virtio_device device;
static struct virtio_config_ops ops;
static unsigned int reads;

static u32 generation(struct virtio_device *dev)
{
    u32 counter = {0};
    counter.octets[3] = reads > 0;
    return counter;
}

static void read_octet(struct virtio_device *dev, unsigned int offset, void *addr, unsigned int len)
{
    if (dev != &device || len != 1)
        __builtin_trap();
    *(unsigned char *)addr = ++reads + offset;
}

int k3_net_fields(void);
int k3_net_fields(void)
{
    u8 v = {{5}}, m = {{112}};
    u16 v16 = {{205, 0}}, mask16 = {{240, 15}};
    u32 v32 = {{255, 17, 2, 0}}, mask32 = {{0, 240, 255, 63}};
    u64 v64 = {{255, 101, 99, 128, 240, 6, 18, 0}};
    u64 m64 = {{0, 255, 255, 255, 255, 255, 255, 255}};
    u64 got;
    __be16 b16 = {{176, 7}};
    __le32 l32;
    __be64 b64;
    int first = -1, width = -1;

    if (u8_encode_bits(v, m).octets[0] != 80 || field_max(m).octets[0] != 7) return 1;
    be16p_replace_bits(&b16, v16, mask16);
    if (b16.octets[0] != 188 || b16.octets[1] != 215 ||
        be16_get_bits(b16, mask16).octets[0] != 205) return 2;
    l32 = le32_encode_bits(v32, mask32);
    if (l32.octets[0] || l32.octets[1] != 240 || l32.octets[2] != 31 ||
        l32.octets[3] != 33) return 3;
    b64 = be64_encode_bits(v64, m64);
    if (b64.octets[0] != 18 || b64.octets[6] != 255 || b64.octets[7]) return 4;
    got = be64_get_bits(b64, m64);
    for (int i = 0; i < 8; i++)
        if (got.octets[i] != v64.octets[i]) return 5;
    got = field_mask(m64);
    if (got.octets[7] || got.octets[6] != 255 || got.octets[0] != 255) return 6;
    got = field_multiplier(m64);
    if (got.octets[0] || got.octets[1] != 1 || got.octets[2]) return 7;
    m.octets[0] = 0;
    if (k3_field_span(m.octets, 1, &first, &width)) return 8;
    m.octets[0] = 13;
    if (k3_field_span(m.octets, 1, &first, &width)) return 9;
    m.octets[0] = 256;
    if (k3_field_span(m.octets, 1, &first, &width)) return 10;
    if (!virtio_legacy_is_little_endian() ||
        __cpu_to_virtio16(false, v16).octets[1] != 205 ||
        __virtio32_to_cpu(true, v32).octets[1] != 17) return 11;
    got = __cpu_to_virtio64(false, v64);
    if (got.octets[7] != 255 || got.octets[1] != 18) return 12;
    got = __virtio64_to_cpu(false, got);
    for (int i = 0; i < 8; i++)
        if (got.octets[i] != v64.octets[i]) return 13;
    ops.generation = generation;
    ops.get = read_octet;
    device.config = &ops;
    __virtio_cread_many(&device, 8, &v16, 2, 1);
    if (reads != 4 || v16.octets[0] != 11 || v16.octets[1] != 13)
        return 14;
    ops.generation = NULL;
    __virtio_cread_many(&device, 0, &v16, 2, 1);
    if (reads != 6 || v16.octets[0] != 5 || v16.octets[1] != 7)
        return 15;
    return 0;
}
