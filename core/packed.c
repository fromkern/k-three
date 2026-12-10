#include "packed.h"

uint8_t bt_pack_trit(trit_t t)
{
    switch (t) {
    case 0:
        return K3_PACKED_ZERO;
    case 1:
        return K3_PACKED_POS;
    case -1:
        return K3_PACKED_NEG;
    default:
        return K3_PACKED_INV;
    }
}

bool bt_unpack_trit(uint8_t bits, trit_t *out)
{
    switch (bits & K3_PACKED_TRIT_MASK) {
    case K3_PACKED_ZERO:
        if (out) *out = 0;
        return true;
    case K3_PACKED_POS:
        if (out) *out = 1;
        return true;
    case K3_PACKED_NEG:
        if (out) *out = -1;
        return true;
    default:
        return false;
    }
}

bool bt_packed_word_valid(uint64_t packed)
{
    if ((packed & ~K3_PACKED_WORD_MASK) != 0) {
        return false;
    }
    for (size_t i = 0; i < K3_TRITS; ++i) {
        uint8_t pair = (uint8_t)((packed >> (i * 2)) & K3_PACKED_TRIT_MASK);
        if (pair == K3_PACKED_INV) {
            return false;
        }
    }
    return true;
}

bool bt_word_pack(const bt_word *w, uint64_t *out)
{
    if (w == NULL || out == NULL || !bt_valid(w->t, K3_TRITS)) {
        return false;
    }
    uint64_t packed = 0;
    for (size_t i = 0; i < K3_TRITS; ++i) {
        uint8_t pair = bt_pack_trit(w->t[i]);
        packed |= ((uint64_t)pair) << (i * 2);
    }
    *out = packed;
    return true;
}

bool bt_word_unpack(uint64_t packed, bt_word *out)
{
    if (out == NULL || !bt_packed_word_valid(packed)) {
        return false;
    }
    for (size_t i = 0; i < K3_TRITS; ++i) {
        uint8_t pair = (uint8_t)((packed >> (i * 2)) & K3_PACKED_TRIT_MASK);
        (void)bt_unpack_trit(pair, &out->t[i]);
    }
    return true;
}

uint64_t bt_packed_neg(uint64_t packed)
{
    uint64_t low_bits = 0;
    uint64_t high_bits = 0;

    for (size_t i = 0; i < K3_TRITS; ++i) {
        low_bits |= UINT64_C(1) << (i * 2);
        high_bits |= UINT64_C(1) << (i * 2 + 1);
    }
    return (((packed & low_bits) << 1) | ((packed & high_bits) >> 1)) &
           K3_PACKED_WORD_MASK;
}

static void store_bits(uint8_t *out, size_t bit_offset, uint64_t value,
                       unsigned bit_count)
{
    for (unsigned i = 0; i < bit_count; ++i) {
        if (((value >> i) & 1u) != 0) {
            size_t bit = bit_offset + i;
            out[bit / 8] |= (uint8_t)(1u << (bit % 8));
        }
    }
}

static uint64_t load_bits(const uint8_t *in, size_t bit_offset,
                          unsigned bit_count)
{
    uint64_t value = 0;

    for (unsigned i = 0; i < bit_count; ++i) {
        size_t bit = bit_offset + i;
        if (((in[bit / 8] >> (bit % 8)) & 1u) != 0) {
            value |= UINT64_C(1) << i;
        }
    }
    return value;
}

size_t bt_packed_stream_size(size_t count)
{
    size_t tail = (count % 4) * 7;
    if (count / 4 > (SIZE_MAX - tail) / 27) return 0;
    return (count / 4) * 27 + tail;
}

size_t bt_pack_stream(const bt_word *words, size_t count, uint8_t *buf, size_t buf_cap)
{
    if (words == NULL || buf == NULL) {
        return 0;
    }

    size_t bytes_written = 0;
    size_t i = 0;

    /* Groups of 4 words: 4 * 54 = 216 bits = 27 bytes. */
    while (count - i >= 4 && buf_cap - bytes_written >= 27) {
        uint8_t group[27];

        for (size_t b = 0; b < sizeof(group); ++b) {
            group[b] = 0;
        }
        for (size_t k = 0; k < 4; ++k) {
            uint64_t packed = 0;
            if (!bt_word_pack(&words[i + k], &packed)) {
                return bytes_written;
            }
            store_bits(group, k * 54, packed, 54);
        }
        for (size_t b = 0; b < sizeof(group); ++b) {
            buf[bytes_written++] = group[b];
        }
        i += 4;
    }

    /* Trailing 1..3 words: 54 bits in 7 bytes each. */
    while (i < count && buf_cap - bytes_written >= 7) {
        uint8_t group[7];
        uint64_t packed = 0;

        if (!bt_word_pack(&words[i], &packed)) {
            return bytes_written;
        }
        for (size_t b = 0; b < sizeof(group); ++b) {
            group[b] = 0;
        }
        store_bits(group, 0, packed, 54);
        for (size_t b = 0; b < sizeof(group); ++b) {
            buf[bytes_written++] = group[b];
        }
        i++;
    }

    return bytes_written;
}

size_t bt_unpack_stream(const uint8_t *buf, size_t byte_count, bt_word *words, size_t words_cap)
{
    if (buf == NULL || words == NULL) {
        return 0;
    }

    size_t words_read = 0;
    size_t b = 0;

    while (byte_count - b >= 27) {
        for (size_t k = 0; k < 4; ++k) {
            if (words_read == words_cap) return words_read;
            uint64_t packed = load_bits(buf + b, k * 54, 54);
            if (!bt_word_unpack(packed, &words[words_read])) {
                return words_read;
            }
            ++words_read;
        }
        b += 27;
    }

    while (byte_count - b >= 7 && words_read < words_cap) {
        uint64_t packed = load_bits(buf + b, 0, 54);
        if ((buf[b + 6] & 0xc0u) != 0 ||
            !bt_word_unpack(packed, &words[words_read])) {
            return words_read;
        }
        ++words_read;
        b += 7;
    }

    return words_read;
}
