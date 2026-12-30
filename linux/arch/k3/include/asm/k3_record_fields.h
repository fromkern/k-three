/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_RECORD_FIELDS_H
#define K3_RECORD_FIELDS_H

#include <linux/types.h>
#include <asm/k3_wire.h>

/* Linux's typed bitfield helpers operate on explicitly sized records.
 * Masks and values use the little-endian uN representation. Only the
 * storage side of a beN operation reverses the octets. */
static inline bool k3_field_span(const unsigned char *mask, int cells,
                                 int *first, int *width)
{
    int start = -1, count = 0;
    if (cells != 1 && cells != 2 && cells != 4 && cells != 8)
        return false;
    for (int i = 0; i < cells; i++) {
        int byte = mask[i];
        if (byte > 255)
            return false;
        for (int j = 0; j < 8; j++, byte /= 2) {
            if (byte % 2) {
                int bit = i * 8 + j;
                if (start < 0)
                    start = bit;
                if (bit != start + count)
                    return false;
                count++;
            }
        }
    }
    if (!count)
        return false;
    *first = start;
    *width = count;
    return true;
}

/* Copy a field in at most two transfers. The staging arrays let the
 * existing wire helpers handle 8-bit fields as well as full 64-bit ones. */
static inline void k3_record_field(unsigned char *dst, const unsigned char *src,
                                   const unsigned char *mask, int cells,
                                   bool big, bool extract)
{
    unsigned char in[8] = {0}, out[8] = {0};
    int first, width;

    if (!k3_field_span(mask, cells, &first, &width))
        __builtin_trap();
    for (int i = 0; i < cells; i++) {
        int index = big ? cells - 1 - i : i;
        in[i] = src[extract ? index : i];
        if (!extract)
            out[i] = dst[index];
    }
    for (int i = 0; i < width; i += 32) {
        int n = width - i > 32 ? 32 : width - i;
        unsigned long part;
        if (!k3_wire_get(in, 8, extract ? first + i : i, n, &part) ||
            !k3_wire_put(out, 8, extract ? i : first + i, n, part))
            __builtin_trap();
    }
    for (int i = 0; i < cells; i++)
        dst[big && !extract ? cells - 1 - i : i] = out[i];
}

static inline u64 field_multiplier(u64 field)
{
    int first, width;
    u64 result = {0};
    if (!k3_field_span(field.octets, 8, &first, &width) ||
        !k3_wire_put(result.octets, 8, first, 1, 1))
        __builtin_trap();
    return result;
}

#define K3_TYPED_FIELD(type, base, big)                                      \
static inline __##type __must_check type##_encode_bits(base val, base mask) \
{                                                                           \
    __##type result = {0};                                                  \
    k3_record_field(result.octets, val.octets, mask.octets, sizeof(base),   \
                    big, false);                                             \
    return result;                                                          \
}                                                                           \
static inline __##type __must_check type##_replace_bits(__##type old,       \
                                                       base val, base mask)  \
{                                                                           \
    k3_record_field(old.octets, val.octets, mask.octets, sizeof(base),      \
                    big, false);                                             \
    return old;                                                             \
}                                                                           \
static inline void type##p_replace_bits(__##type *p, base val, base mask)   \
{                                                                           \
    *p = type##_replace_bits(*p, val, mask);                                \
}                                                                           \
static inline base __must_check type##_get_bits(__##type rec, base mask)    \
{                                                                           \
    base value = {0};                                                       \
    k3_record_field(value.octets, rec.octets, mask.octets, sizeof(base),    \
                    big, true);                                              \
    return value;                                                           \
}

#define K3_TYPED_FIELDS(n)             \
    K3_TYPED_FIELD(u##n, u##n, false)  \
    K3_TYPED_FIELD(le##n, u##n, false) \
    K3_TYPED_FIELD(be##n, u##n, true)

K3_TYPED_FIELD(u8, u8, false)
K3_TYPED_FIELDS(16)
K3_TYPED_FIELDS(32)
K3_TYPED_FIELDS(64)
#undef K3_TYPED_FIELDS
#undef K3_TYPED_FIELD

static inline u64 field_mask(u64 mask)
{
    return u64_get_bits(mask, mask);
}

#define K3_FIELD_MAX(n)                                   \
static inline u##n k3_u##n##_max(u##n mask)               \
{                                                         \
    return u##n##_get_bits(mask, mask);                    \
}

K3_FIELD_MAX(8)
K3_FIELD_MAX(16)
K3_FIELD_MAX(32)
K3_FIELD_MAX(64)
#undef K3_FIELD_MAX

#define field_max(mask) _Generic((mask), u8: k3_u8_max, u16: k3_u16_max, \
                                 u32: k3_u32_max, u64: k3_u64_max)(mask)

#endif
