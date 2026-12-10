#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "packed.h"
#include "ternary.h"

static long g_checks = 0;
static long g_failures = 0;

static void check(bool cond, const char *msg)
{
    ++g_checks;
    if (!cond) {
        ++g_failures;
        fprintf(stderr, "FAIL: %s\n", msg);
    }
}

static void test_trit_packing(void)
{
    check(bt_pack_trit(0) == K3_PACKED_ZERO, "pack 0");
    check(bt_pack_trit(1) == K3_PACKED_POS, "pack +1");
    check(bt_pack_trit(-1) == K3_PACKED_NEG, "pack -1");
    check(bt_pack_trit(2) == K3_PACKED_INV, "pack invalid");

    trit_t t = 99;
    check(bt_unpack_trit(K3_PACKED_ZERO, &t) && t == 0, "unpack 0");
    check(bt_unpack_trit(K3_PACKED_POS, &t) && t == 1, "unpack +1");
    check(bt_unpack_trit(K3_PACKED_NEG, &t) && t == -1, "unpack -1");
    check(!bt_unpack_trit(K3_PACKED_INV, &t), "unpack invalid 11");
}

static void roundtrip(int64_t val, const char *label)
{
    bt_word w;
    bt_word w2;
    uint64_t packed = 0;

    if (!bt_word_from_i64(val, &w)) {
        check(false, "bt_word_from_i64 failed");
        return;
    }

    check(bt_word_pack(&w, &packed), label);
    check(bt_packed_word_valid(packed), "packed word must be valid");
    check((packed & ~K3_PACKED_WORD_MASK) == 0, "packed word fits 54 bits");

    check(bt_word_unpack(packed, &w2), "unpack valid word");
    check(bt_word_value(&w2) == val, "round-trip value match");

    uint64_t neg_packed = bt_packed_neg(packed);
    bt_word neg_word;
    check(bt_word_unpack(neg_packed, &neg_word), "unpack negated word");
    check(bt_word_value(&neg_word) == -val, "negated value match");
}

static void test_words(void)
{
    const int64_t values[] = {
        0, 1, -1, 2, -2, 40, -40, 41, -41,
        9840, -9840, 9841, -9841, 9842, -9842,
        K3_WORD_MAX, K3_WORD_MIN,
        K3_WORD_MAX - 1, K3_WORD_MIN + 1,
        INT64_C(1234567890123), INT64_C(-1234567890123),
        INT64_C(2541865828329), INT64_C(-2541865828329)
    };

    for (size_t i = 0; i < sizeof values / sizeof values[0]; ++i) {
        roundtrip(values[i], "boundary round-trip");
    }

    uint64_t state = UINT64_C(0x9e3779b97f4a7c15);
    for (int i = 0; i < 20000; ++i) {
        state ^= state << 13;
        state ^= state >> 7;
        state ^= state << 17;
        uint64_t span = (uint64_t)(2 * K3_WORD_MAX) + 1;
        int64_t value = (int64_t)(state % span) - K3_WORD_MAX;
        roundtrip(value, "random round-trip");
    }
}

static void test_invalid_packed(void)
{
    /* Any packed word with '11' in any trit position is rejected. */
    for (size_t pos = 0; pos < K3_TRITS; ++pos) {
        uint64_t bad_packed = ((uint64_t)K3_PACKED_INV) << (pos * 2);
        check(!bt_packed_word_valid(bad_packed), "word with 11 must be invalid");
        bt_word dummy;
        check(!bt_word_unpack(bad_packed, &dummy), "unpacking word with 11 must fail");
    }

    /* Bits outside the 54-bit range. */
    check(!bt_packed_word_valid(UINT64_C(1) << K3_PACKED_BITS),
          "bit 54 set must be invalid");
    check(!bt_packed_word_valid(UINT64_MAX), "all bits set must be invalid");
}

static void test_stream_packing(void)
{
    #define STREAM_WORDS 17
    bt_word original[STREAM_WORDS];
    for (size_t i = 0; i < STREAM_WORDS; ++i) {
        int64_t v = (int64_t)(i * 500) - 4000;
        (void)bt_word_from_i64(v, &original[i]);
    }

    size_t expected = (STREAM_WORDS / 4) * 27 + (STREAM_WORDS % 4) * 7;
    check(bt_packed_stream_size(STREAM_WORDS) == expected,
          "stream size helper match");

    uint8_t buf[256];
    size_t written = bt_pack_stream(original, STREAM_WORDS, buf, sizeof(buf));
    /* 17 words: 4 groups of 4 words (4 * 27 = 108 bytes) + 1 word (7 bytes). */
    check(written == expected, "stream pack size match");

    bt_word recovered[STREAM_WORDS];
    size_t words_read = bt_unpack_stream(buf, written, recovered, STREAM_WORDS);
    check(words_read == STREAM_WORDS, "stream unpack count match");

    for (size_t i = 0; i < STREAM_WORDS; ++i) {
        check(bt_word_value(&original[i]) == bt_word_value(&recovered[i]),
              "stream round-trip value match");
    }

    /* Exact group sizes: 4 words -> 27 bytes, 1 word -> 7 bytes. */
    bt_word four[4];
    uint8_t group[27];
    for (size_t i = 0; i < 4; ++i) {
        (void)bt_word_from_i64((int64_t)i - 2, &four[i]);
    }
    check(bt_packed_stream_size(4) == 27, "4 words -> 27 bytes");
    check(bt_pack_stream(four, 4, group, sizeof(group)) == 27,
          "4-word stream length");
    check(bt_unpack_stream(group, sizeof(group), four, 4) == 4,
          "4-word stream unpack");
}

static void test_corrupt_stream(void)
{
    uint8_t data[27] = {0};
    bt_word words[4];
    data[0] = 3;
    check(bt_unpack_stream(data, 27, words, 4) == 0,
          "invalid first word does not count as decoded");
    memset(data, 0, sizeof(data));
    data[26] = 0xc0;
    check(bt_unpack_stream(data, 27, words, 4) == 3,
          "invalid final grouped word is excluded");
    memset(data, 0, sizeof(data));
    data[6] = 0x40;
    check(bt_unpack_stream(data, 7, words, 1) == 0,
          "nonzero trailing padding is invalid");
    check(bt_packed_stream_size(SIZE_MAX) == 0, "oversized stream rejects overflow");
    bt_word source[4];
    for (int i = 0; i < 4; ++i) bt_word_from_i64(i + 11, &source[i]);
    check(bt_pack_stream(source, 4, data, sizeof(data)) == 27, "prepare grouped stream");
    check(bt_unpack_stream(data, 27, words, 3) == 3, "decode a bounded group prefix");
    for (int i = 0; i < 3; ++i)
        check(bt_word_value(&words[i]) == i + 11, "bounded group keeps bit offsets");

}

int main(void)
{
    test_corrupt_stream();
    test_trit_packing();
    test_words();
    test_invalid_packed();
    test_stream_packing();

    printf("test_packed: %ld checks, %ld failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
